// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/runtime/app_services.hpp"

#include <QMetaObject>
#include <chrono>
#include <stdexcept>
#include <thread>

#include "apollo/services/config/config_store.hpp"
#include "apollo/services/lyrics/word_lyrics_client.hpp"
#include "apollo/services/lyrics/word_lyrics_service.hpp"
#include "apollo/services/output/alsa_devices.hpp"
#include "apollo/services/output/device_reservation.hpp"
#include "apollo/services/output/hw_params.hpp"

namespace apollo::services {

std::string loginErrorMessage(const std::exception& error, const std::string& serverUrl) {
    if (const auto* subsonic = dynamic_cast<const SubsonicError*>(&error)) {
        if (subsonic->code == 40) return "Wrong username or password";
        std::string message = subsonic->what();
        return message.empty() ? "Navidrome refused the request" : message;
    }
    return "Can't reach Navidrome at " + serverUrl;
}

OutputHold reserveExclusive(const Config& config) {
    if (config.outputMode != OutputMode::Exclusive) return {};
    std::optional<AlsaDevice> device = alsa_devices::find(config.exclusiveDevice);
    if (!device) throw std::runtime_error(config.exclusiveDevice + " isn't connected");
    auto reservation = std::make_shared<DeviceReservation>("Audio" + std::to_string(device->card), "Apollo");
    if (!reservation->acquire()) throw std::runtime_error(device->label + " is in use by another app");
    // Give PipeWire a moment to let go of the device before mpv opens it.
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    return reservation;
}

AppServices::AppServices(DataDirs dirs, AppOptions options, QObject* parent)
    : QObject(parent), dirs_(std::move(dirs)), options_(std::move(options)), config_(loadConfig(dirs_.config)) {
    volumeSave_.setSingleShot(true);
    volumeSave_.setInterval(500);
    connect(&volumeSave_, &QTimer::timeout, this, [this] { saveConfig(dirs_.config, config()); });
}

Config AppServices::config() const {
    std::lock_guard lock(configMutex_);
    return config_;
}

void AppServices::store(const Config& config) {
    {
        std::lock_guard lock(configMutex_);
        config_ = config;
    }
    saveConfig(dirs_.config, config);
}

AppServices::~AppServices() {
    background_.stop();
    if (volumeSave_.isActive()) saveConfig(dirs_.config, config());
    session_.reset();
}

void AppServices::setConfig(const Config& config) {
    store(config);
    // Brainz secrets come from the keyring, which may block; rebuild the sync on a worker, swap it in on this thread.
    background_.post([this, config] {
        Secrets secrets = readSecrets(config);
        auto brainz = std::shared_ptr<BrainzSync>(makeBrainzSync(config, secrets.musicBrainzPassword, secrets.listenBrainzToken));
        QMetaObject::invokeMethod(
            this,
            [this, brainz] {
                if (session_) session_->brainz = brainz;
            },
            Qt::QueuedConnection);
    });
}

AppServices::Secrets AppServices::readSecrets(const Config& config) const {
    const Keyring& keyring = options_.keyring;
    Secrets secrets;
    if (!config.musicBrainzUser.empty()) secrets.musicBrainzPassword = keyring.get(Keyring::musicBrainzKey(config.musicBrainzUser));
    secrets.listenBrainzToken = keyring.get(std::string(Keyring::LISTENBRAINZ_KEY));
    return secrets;
}

void AppServices::connectSaved() {
    Config config = this->config();
    background_.post([this, config] {
        std::optional<std::string> saved = options_.keyring.get(config.user);
        if (!saved) {
            QMetaObject::invokeMethod(this, [this] { emit loginNeeded(); }, Qt::QueuedConnection);
            return;
        }
        tryConnect(config, *saved, false);
    });
}

void AppServices::login(const std::string& serverUrl, const std::string& user, const std::string& password) {
    Config config = this->config();
    config.serverUrl = serverUrl;
    config.user = user;
    background_.post([this, config, password] { tryConnect(config, password, true); });
}

// Runs on background_.
void AppServices::tryConnect(Config config, std::string password, bool save) {
    auto api = std::make_unique<SubsonicClient>(config.serverUrl, config.user, password);
    try {
        api->ping();
    } catch (const std::exception& e) {
        QString message = QString::fromStdString(loginErrorMessage(e, config.serverUrl));
        QMetaObject::invokeMethod(this, [this, message] { emit loginFailed(message); }, Qt::QueuedConnection);
        return;
    }
    if (save) options_.keyring.set(config.user, password);
    Secrets secrets = readSecrets(config);
    // The session's QObjects must be made on the UI thread; unique_ptr can't be captured by a copyable lambda.
    auto shared = std::make_shared<std::unique_ptr<SubsonicClient>>(std::move(api));
    QMetaObject::invokeMethod(
        this,
        [this, shared, secrets, config, save] {
            if (save) {
                Config next = this->config();
                next.serverUrl = config.serverUrl;
                next.user = config.user;
                store(next);
            }
            startSession(std::move(*shared), secrets);
            emit connected();
        },
        Qt::QueuedConnection);
}

void AppServices::startSession(std::unique_ptr<SubsonicClient> api, const Secrets& secrets) {
    session_.reset();
    auto s = std::make_unique<Session>();
    SubsonicClient& client = *api;
    s->api = std::move(api);
    s->taste = std::make_unique<TasteService>(client, dirs_.cache / TASTE_FILE);
    s->engine = std::make_unique<MixEngine>(client, noHooks(), s->taste->taste());
    s->continuous = std::make_unique<ContinuousPlay>(*s->engine, client, [this] {
        Config c = config();
        return ContinuousSettings{c.continuousPlay, c.randomFallback, c.keepPlayed};
    });

    PlayerOptions options;
    options.outputArgs = outputArgs;
    options.reserveOutput = reserveExclusive;
    options.deviceLabel = [](const Config& c) {
        std::optional<AlsaDevice> device = alsa_devices::find(c.exclusiveDevice);
        return device ? device->label : c.exclusiveDevice;
    };
    options.deviceRateProbe = [this] { return hw_params::probe(config()); };
    options.saveVolume = [this](int volume) {
        {
            std::lock_guard lock(configMutex_);
            config_.volume = volume;
        }
        volumeSave_.start();
    };
    s->player = std::make_unique<PlayerController>(client, *s->engine, *s->continuous, [this] { return config(); },
                                                   s->taste->taste(), std::move(options));

    s->outputs = std::make_unique<OutputWatcher>([this] { return config(); });
    s->eqStore = std::make_unique<EqStore>(dirs_.config / EQ_DIR);
    s->eq = std::make_unique<EqController>(*s->eqStore, *s->player, s->outputs->outputId(), [this] { return config(); },
                                           [this](const Config& next) { store(next); });
    connect(s->outputs.get(), &OutputWatcher::outputChanged, s->eq.get(), &EqController::setOutputId);

    s->mpris = std::make_unique<Mpris>(*s->player, options_.mprisSuffix, [&client](const std::string& id) {
        return std::optional<std::string>(client.coverArtUrl(id, 512));
    });
    if (!s->mpris->registered()) s->mpris.reset();

    s->art = std::make_unique<HiResArt>([&client](const std::string& id) { return client.coverArtUrl(id, std::nullopt); },
                                        dirs_.cache / COVERS_DIR);

    Config c = config();
    std::string wordsUrl = c.wordLyricsUrl.empty() ? deriveWordLyricsUrl(c.serverUrl) : c.wordLyricsUrl;
    auto words = std::make_unique<WordLyricsService>(WordLyricsClient(wordsUrl, [&client] { return client.authParams(); }),
                                                     dirs_.cache / WORD_LYRICS_DIR);
    s->lyrics = std::make_unique<LyricsService>(client, dirs_.cache / LYRICS_DIR, std::move(words));

    s->artists = std::make_unique<ArtistIdentity>(client, dirs_.cache / ARTISTS_FILE);
    s->work = std::make_unique<Executor>();
    ArtistIdentity* artists = s->artists.get();
    s->work->post([artists] { artists->refresh(); });

    s->brainz = makeBrainzSync(c, secrets.musicBrainzPassword, secrets.listenBrainzToken);
    session_ = std::move(s);
}

}  // namespace apollo::services
