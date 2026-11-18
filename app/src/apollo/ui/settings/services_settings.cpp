// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/settings/services_settings.hpp"

#include <QMetaObject>

#include "apollo/services/runtime/app_services.hpp"

namespace apollo::ui {

namespace {

QString qs(const std::string& text) { return QString::fromStdString(text); }

std::optional<QString> qs(const std::optional<std::string>& text) {
    if (!text) return std::nullopt;
    return QString::fromStdString(*text);
}

}  // namespace

ServicesSettings::ServicesSettings(services::AppServices& services, QObject* parent)
    : SettingsSource(parent), services_(services) {
    using services::AppServices;
    connect(&services_, &AppServices::configChanged, this, &SettingsSource::changed);
    connect(&services_, &AppServices::outputInfoChanged, this, &SettingsSource::changed);
    connect(&services_, &AppServices::brainzChanged, this, &SettingsSource::changed);
    connect(&services_, &AppServices::imported, this, [this](const QString& summary) {
        import_ = ImportState{.status = summary, .busy = false};
        emit changed();
    });
}

SettingsState ServicesSettings::state() const {
    const services::Config c = services_.config();
    SettingsState s;
    s.serverUrl = qs(c.serverUrl);
    s.user = qs(c.user);
    s.exclusive = c.outputMode == services::OutputMode::Exclusive;
    for (const services::AlsaDevice& d : services_.outputDevices()) s.devices.push_back({qs(d.id), qs(d.label)});
    s.device = qs(c.exclusiveDevice);
    s.continuousPlay = c.continuousPlay;
    s.randomFallback = c.randomFallback;
    // The PipeWire checks are about shared playback; a re-check is on its way after a mode change.
    if (!s.exclusive) {
        for (const std::string& w : services_.outputWarnings()) s.warnings << qs(w);
    }
    s.glass = GlassPrefs::parse(c.glassStyle);
    s.reduceMotion = c.reduceMotion;
    s.shell = parseShellLayout(c.shell);
    s.nowPlaying = parseNowPlayingLayout(c.nowPlaying);
    return s;
}

void ServicesSettings::change(const SettingsState& next) {
    services::Config c = services_.config();
    c.outputMode = next.exclusive ? services::OutputMode::Exclusive : services::OutputMode::Shared;
    c.exclusiveDevice = next.device.toStdString();
    c.continuousPlay = next.continuousPlay;
    c.randomFallback = next.randomFallback;
    c.glassStyle = GlassPrefs::name(next.glass);
    c.reduceMotion = next.reduceMotion;
    c.shell = next.shell == ShellLayout::Islands ? "Islands" : "TopBar";
    c.nowPlaying = nowPlayingLayoutName(next.nowPlaying);
    if (c != services_.config()) services_.setConfig(c);
}

void ServicesSettings::refreshOutput() { services_.refreshOutputInfo(); }

void ServicesSettings::signOut() {
    // Signing out deletes the shell, this object and the page whose button is calling: do it once the click is over.
    QMetaObject::invokeMethod(&services_, [s = &services_] { s->signOut(); }, Qt::QueuedConnection);
}

BrainzSettings ServicesSettings::brainz() const {
    const services::BrainzState b = services_.brainzState();
    return BrainzSettings{
        .musicBrainzUser = qs(b.musicBrainzUser),
        .musicBrainzOn = b.musicBrainzOn,
        .listenBrainzConnected = b.listenBrainzConnected,
        .listenBrainzOn = b.listenBrainzOn,
        .status = qs(b.status),
        .busy = b.busy,
    };
}

void ServicesSettings::connectMusicBrainz(const QString& user, const QString& password) {
    services_.connectMusicBrainz(user.toStdString(), password.toStdString());
}

void ServicesSettings::disconnectMusicBrainz() { services_.disconnectMusicBrainz(); }
void ServicesSettings::setMusicBrainzOn(bool on) { services_.setMusicBrainzOn(on); }
void ServicesSettings::connectListenBrainz(const QString& token) { services_.connectListenBrainz(token.toStdString()); }
void ServicesSettings::disconnectListenBrainz() { services_.disconnectListenBrainz(); }
void ServicesSettings::setListenBrainzOn(bool on) { services_.setListenBrainzOn(on); }
void ServicesSettings::syncAll() { services_.syncAll(); }

void ServicesSettings::importFromLegacy() {
    if (import_.busy) return;
    import_.busy = true;
    emit changed();
    services_.importFromLegacy();
}

}  // namespace apollo::ui
