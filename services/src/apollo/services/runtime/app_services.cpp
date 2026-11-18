// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/runtime/app_services.hpp"

#include <QMetaObject>
#include <chrono>
#include <stdexcept>
#include <thread>

#include "apollo/services/config/config_store.hpp"
#include "apollo/services/config/importer.hpp"
#include "apollo/services/lyrics/word_lyrics_client.hpp"
#include "apollo/services/lyrics/word_lyrics_service.hpp"
#include "apollo/services/output/alsa_devices.hpp"
#include "apollo/services/output/device_reservation.hpp"
#include "apollo/services/output/hw_params.hpp"
#include "apollo/services/sync/brainz.hpp"
#include "apollo/services/taste/file_taste_cache.hpp"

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
    const Config before = this->config();
    store(config);
    applyOutput(before, config);
    emit configChanged();
    // The MusicBrainz user may have changed, and secrets come from the keyring, which may block: read them on a
    // worker, rebuild the sync back on this thread.
    background_.post([this, config, generation = generation_] {
        Secrets secrets = readSecrets(config);
        QMetaObject::invokeMethod(
            this,
            [this, secrets, generation] {
                if (generation != generation_ || !session_) return;
                secrets_ = secrets;
                rebuildBrainz();
                emit brainzChanged();
            },
            Qt::QueuedConnection);
    });
}

void AppServices::applyOutput(const Config& before, const Config& now) {
    const bool outputChanged = now.outputMode != before.outputMode || now.exclusiveDevice != before.exclusiveDevice;
    if (session_ && outputChanged) {
        session_->player->restartOutput();
        session_->outputs->refresh();
    }
    if (now.outputMode != before.outputMode) refreshOutputInfo();
}

AppServices::Secrets AppServices::readSecrets(const Config& config) const {
    const Keyring& keyring = options_.keyring;
    Secrets secrets;
    if (!config.musicBrainzUser.empty()) secrets.musicBrainzPassword = keyring.get(Keyring::musicBrainzKey(config.musicBrainzUser));
    secrets.listenBrainzToken = keyring.get(std::string(Keyring::LISTENBRAINZ_KEY));
    return secrets;
}

void AppServices::connectSaved() {
    // The config is read on the worker, after a first-launch import queued before this job.
    background_.post([this] {
        Config config = this->config();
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
    endSession();
    ++generation_;
    secrets_ = secrets;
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
    options.extraMpvArgs = options_.extraMpvArgs;
    options.reserveOutput = options_.reserveOutput;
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

    s->artists = std::make_unique<ArtistIdentity>(client, dirs_.cache / ARTISTS_FILE, std::chrono::milliseconds{1'100},
                                                  options_.artistSearchUrl);
    s->work = std::make_unique<Executor>();
    ArtistIdentity* artists = s->artists.get();
    s->work->post([artists] { artists->refresh(); });

    s->brainz = makeSync(c, secrets);
    session_ = std::move(s);
}

void AppServices::endSession() {
    if (!session_) return;
    emit aboutToEndSession();
    ++generation_;
    session_.reset();
    secrets_ = {};
    brainzStatus_.reset();
    brainzBusy_ = false;
}

void AppServices::signOut() {
    endSession();
    emit signedOut();
}

void AppServices::refreshOutputInfo() {
    background_.post([this] {
        std::vector<AlsaDevice> devices = options_.listDevices();
        // As the old app: the PipeWire checks only matter when playback is shared.
        std::vector<std::string> warnings;
        if (config().outputMode == OutputMode::Shared) warnings = options_.pipewireWarnings();
        QMetaObject::invokeMethod(
            this,
            [this, devices = std::move(devices), warnings = std::move(warnings)] {
                outputDevices_ = devices;
                outputWarnings_ = warnings;
                emit outputInfoChanged();
            },
            Qt::QueuedConnection);
    });
}

// --- MusicBrainz and ListenBrainz (Main BrainzActions) ---

std::unique_ptr<BrainzSync> AppServices::makeSync(const Config& config, const Secrets& secrets) const {
    return makeBrainzSync(config, secrets.musicBrainzPassword, secrets.listenBrainzToken, options_.musicBrainzUrl,
                          options_.listenBrainzUrl);
}

void AppServices::rebuildBrainz() {
    if (session_) session_->brainz = makeSync(config(), secrets_);
}

void AppServices::setBrainzStatus(std::optional<std::string> status) {
    brainzStatus_ = std::move(status);
    emit brainzChanged();
}

BrainzState AppServices::brainzState() const {
    const Config c = config();
    BrainzState state;
    if (!c.musicBrainzUser.empty() && secrets_.musicBrainzPassword) state.musicBrainzUser = c.musicBrainzUser;
    state.musicBrainzOn = c.musicBrainzOn;
    state.listenBrainzConnected = secrets_.listenBrainzToken.has_value();
    state.listenBrainzOn = c.listenBrainzOn;
    state.status = brainzStatus_;
    state.busy = brainzBusy_;
    return state;
}

void AppServices::connectMusicBrainz(const std::string& user, const std::string& password) {
    background_.post([this, user, password, generation = generation_] {
        const bool saved = options_.keyring.set(Keyring::musicBrainzKey(user), password, "Apollo (MusicBrainz)");
        QMetaObject::invokeMethod(
            this,
            [this, user, password, saved, generation] {
                if (!saved) {
                    if (generation == generation_) setBrainzStatus("Couldn't save the MusicBrainz password to the keyring");
                    return;
                }
                Config next = config();
                next.musicBrainzUser = user;
                next.musicBrainzOn = true;
                store(next);
                emit configChanged();
                if (generation != generation_) return;
                secrets_.musicBrainzPassword = password;
                rebuildBrainz();
                setBrainzStatus("Connected to MusicBrainz as " + user);
            },
            Qt::QueuedConnection);
    });
}

void AppServices::disconnectMusicBrainz() {
    Config next = config();
    if (!next.musicBrainzUser.empty()) {
        background_.post([this, key = Keyring::musicBrainzKey(next.musicBrainzUser)] { options_.keyring.clear(key); });
    }
    next.musicBrainzUser.clear();
    store(next);
    secrets_.musicBrainzPassword.reset();
    rebuildBrainz();
    emit configChanged();
    setBrainzStatus(std::nullopt);
}

void AppServices::setMusicBrainzOn(bool on) {
    Config next = config();
    next.musicBrainzOn = on;
    store(next);
    rebuildBrainz();
    emit configChanged();
    emit brainzChanged();
}

void AppServices::connectListenBrainz(const std::string& token) {
    background_.post([this, token, generation = generation_] {
        std::optional<std::string> name;
        try {
            name = ListenBrainz(token, options_.listenBrainzUrl).validate();
        } catch (const std::exception&) {
            // Unreachable counts as not valid, as the old app's runCatching.
        }
        bool saved = false;
        std::string status;
        if (!name) {
            status = "That ListenBrainz token isn't valid";
        } else if (!options_.keyring.set(std::string(Keyring::LISTENBRAINZ_KEY), token, "Apollo (ListenBrainz)")) {
            status = "Couldn't save the ListenBrainz token to the keyring";
        } else {
            saved = true;
            status = "Connected to ListenBrainz as " + *name;
        }
        QMetaObject::invokeMethod(
            this,
            [this, token, saved, status, generation] {
                if (generation != generation_) return;
                if (saved) {
                    secrets_.listenBrainzToken = token;
                    rebuildBrainz();
                }
                setBrainzStatus(status);
            },
            Qt::QueuedConnection);
    });
}

void AppServices::disconnectListenBrainz() {
    background_.post([this] { options_.keyring.clear(std::string(Keyring::LISTENBRAINZ_KEY)); });
    secrets_.listenBrainzToken.reset();
    rebuildBrainz();
    setBrainzStatus(std::nullopt);
}

void AppServices::setListenBrainzOn(bool on) {
    Config next = config();
    next.listenBrainzOn = on;
    store(next);
    rebuildBrainz();
    emit configChanged();
    emit brainzChanged();
}

void AppServices::syncAll() {
    if (!session_ || brainzBusy_) return;
    std::shared_ptr<BrainzSync> sync = session_->brainz;
    if (!sync) return;
    brainzBusy_ = true;
    emit brainzChanged();
    SubsonicApi& api = *session_->api;
    // session.work is joined before the api goes, so the reference stays good while the job runs.
    session_->work->post([this, sync, &api, generation = generation_] {
        auto report = [this, generation](const std::string& status, bool done) {
            QMetaObject::invokeMethod(
                this,
                [this, generation, status, done] {
                    if (generation != generation_) return;
                    if (done) brainzBusy_ = false;
                    setBrainzStatus(status);
                },
                Qt::QueuedConnection);
        };
        std::string result;
        try {
            result = sync->syncAll(api, [&report](const std::string& line) { report("Syncing… " + line, false); });
        } catch (const std::exception& e) {
            result = *e.what() ? e.what() : "Sync failed";
        }
        report(result, true);
    });
}

// --- Import from the old app ---

void AppServices::importFromLegacy() {
    background_.post([this] { runImport(); });
}

void AppServices::importOnFirstLaunch() {
    background_.post([this] {
        if (isFirstLaunch(dirs_)) runImport();
    });
}

void AppServices::runImport() {
    const Config before = config();
    std::string summary;
    try {
        summary = importLegacy(options_.legacy ? *options_.legacy : legacyDirs(), dirs_);
    } catch (const std::exception& e) {
        summary = e.what();
    }
    Config loaded = loadConfig(dirs_.config);
    {
        // Set here rather than on the UI thread, so a connectSaved() queued behind this job sees it.
        std::lock_guard lock(configMutex_);
        config_ = loaded;
    }
    Secrets secrets = readSecrets(loaded);
    std::optional<TasteSnapshot> taste = FileTasteCache(dirs_.cache / TASTE_FILE).load();
    QMetaObject::invokeMethod(
        this,
        [this, secrets, summary, before, taste = std::move(taste)] {
            if (session_) {
                secrets_ = secrets;
                rebuildBrainz();
                reloadImported(before, taste);
            }
            emit configChanged();
            emit brainzChanged();
            emit imported(QString::fromStdString(summary));
        },
        Qt::QueuedConnection);
}

void AppServices::reloadImported(const Config& before, std::optional<TasteSnapshot> taste) {
    Session& s = *session_;
    applyOutput(before, config());
    s.eq->reloadFromDisk();
    if (taste) s.taste->replace(std::move(*taste));
    s.art->reloadIndex();
    // refresh() reads artists.json again and hands the new grouping to setOnChanged's callback.
    ArtistIdentity* artists = s.artists.get();
    s.work->post([artists] { artists->refresh(); });
}

}  // namespace apollo::services
