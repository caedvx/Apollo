// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/mpris/mpris.hpp"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QStringList>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <utility>

#include "apollo/services/mpris/mpris_adaptors.hpp"

namespace apollo::services {

namespace {

QString qs(const std::string& s) { return QString::fromStdString(s); }

QString trackPath(const std::string& id) {
    // One '_' per code point that is not [A-Za-z0-9_], as the the old app regex does.
    QString path = QStringLiteral("/com/caedvx/apollo/track/");
    for (char32_t c : QString::fromStdString(id).toUcs4()) {
        bool keep = (c >= U'A' && c <= U'Z') || (c >= U'a' && c <= U'z') || (c >= U'0' && c <= U'9') || c == U'_';
        path += keep ? QChar(static_cast<char16_t>(c)) : QChar(u'_');
    }
    return path;
}

QString nextConnectionName() {
    static std::atomic<int> counter = 0;
    return QStringLiteral("apollo-mpris-%1").arg(counter++);
}

}  // namespace

Mpris::Mpris(PlayerActions& player, const std::string& busSuffix, CoverUrl coverUrl, std::function<void()> raise,
             std::function<void()> quit, QObject* parent)
    : QObject(parent),
      player_(player),
      coverUrl_(std::move(coverUrl)),
      raise_(std::move(raise)),
      quit_(std::move(quit)),
      connectionName_(nextConnectionName()),
      busName_(QStringLiteral("org.mpris.MediaPlayer2.") + qs(busSuffix)) {
    new MprisRootAdaptor(this);
    new MprisPlayerAdaptor(this);

    PlayerState s = player_.state();
    const Song* song = s.current();
    lastId_ = song ? std::optional(song->id) : std::nullopt;
    lastPlaying_ = s.playing;
    lastDurationMs_ = s.durationMs;
    lastVolume_ = s.volume;

    // A private connection, so the bus name and object path belong to this instance alone.
    QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connectionName_);
    if (!bus.isConnected()) return;
    // Export first: watchers such as playerctld query the object the moment the name appears.
    if (!bus.registerObject(OBJECT_PATH, this, QDBusConnection::ExportAdaptors)) return;
    if (!bus.registerService(busName_)) return;
    registered_ = true;

    connect(&player_, &PlayerActions::stateChanged, this, &Mpris::onStateChanged);
    sendPropertiesChanged({
        {QStringLiteral("PlaybackStatus"), playbackStatus()},
        {QStringLiteral("Metadata"), metadata()},
        {QStringLiteral("CanGoNext"), true},
        {QStringLiteral("CanGoPrevious"), true},
    });
}

Mpris::~Mpris() {
    QDBusConnection bus(connectionName_);
    if (bus.isConnected()) {
        bus.unregisterObject(OBJECT_PATH);
        bus.unregisterService(busName_);
    }
    QDBusConnection::disconnectFromBus(connectionName_);
}

QString Mpris::playbackStatus() const {
    PlayerState s = player_.state();
    if (!s.current()) return QStringLiteral("Stopped");
    return s.playing ? QStringLiteral("Playing") : QStringLiteral("Paused");
}

QVariantMap Mpris::metadata() const {
    PlayerState s = player_.state();
    const Song* song = s.current();
    if (!song) return {{QStringLiteral("mpris:trackid"), QVariant::fromValue(QDBusObjectPath(NO_TRACK))}};
    std::int64_t lengthMs = s.durationMs > 0 ? s.durationMs : std::int64_t{song->durationSec.value_or(0)} * 1000;
    QVariantMap m{
        {QStringLiteral("mpris:trackid"), QVariant::fromValue(QDBusObjectPath(trackPath(song->id)))},
        {QStringLiteral("xesam:title"), qs(song->title)},
        {QStringLiteral("mpris:length"), QVariant::fromValue(qlonglong{lengthMs * 1000})},
    };
    if (song->artist) m[QStringLiteral("xesam:artist")] = QStringList{qs(*song->artist)};
    if (song->album) m[QStringLiteral("xesam:album")] = qs(*song->album);
    if (song->coverArt && coverUrl_) {
        if (std::optional<std::string> url = coverUrl_(*song->coverArt)) m[QStringLiteral("mpris:artUrl")] = qs(*url);
    }
    return m;
}

void Mpris::raise() const {
    if (raise_) raise_();
}

void Mpris::quit() const {
    if (quit_) quit_();
}

void Mpris::onStateChanged() {
    PlayerState s = player_.state();
    if (s.volume != lastVolume_) {
        lastVolume_ = s.volume;
        sendPropertiesChanged({{QStringLiteral("Volume"), s.volume / 100.0}});
    }
    const Song* song = s.current();
    std::optional<std::string> id = song ? std::optional(song->id) : std::nullopt;
    if (id == lastId_ && s.playing == lastPlaying_ && s.durationMs == lastDurationMs_) return;
    lastId_ = id;
    lastPlaying_ = s.playing;
    lastDurationMs_ = s.durationMs;
    sendPropertiesChanged({
        {QStringLiteral("PlaybackStatus"), playbackStatus()},
        {QStringLiteral("Metadata"), metadata()},
        {QStringLiteral("CanGoNext"), true},
        {QStringLiteral("CanGoPrevious"), true},
    });
}

void Mpris::sendPropertiesChanged(const QVariantMap& changed) {
    QDBusMessage signal = QDBusMessage::createSignal(OBJECT_PATH, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                     QStringLiteral("PropertiesChanged"));
    signal << QString(PLAYER_IFACE) << changed << QStringList{};
    QDBusConnection(connectionName_).send(signal);
}

MprisRootAdaptor::MprisRootAdaptor(Mpris* mpris) : QDBusAbstractAdaptor(mpris), mpris_(mpris) {}

MprisPlayerAdaptor::MprisPlayerAdaptor(Mpris* mpris) : QDBusAbstractAdaptor(mpris), mpris_(mpris) {}

double MprisPlayerAdaptor::volume() const { return mpris_->player().state().volume / 100.0; }

void MprisPlayerAdaptor::setVolume(double v) { mpris_->player().setVolume(static_cast<int>(std::lround(v * 100))); }

qlonglong MprisPlayerAdaptor::position() const { return mpris_->player().state().positionMs * 1000; }

void MprisPlayerAdaptor::Next() { mpris_->player().next(); }

void MprisPlayerAdaptor::Previous() { mpris_->player().previous(); }

void MprisPlayerAdaptor::Pause() {
    if (mpris_->player().state().playing) mpris_->player().toggle();
}

void MprisPlayerAdaptor::PlayPause() { mpris_->player().toggle(); }

void MprisPlayerAdaptor::Stop() {
    if (mpris_->player().state().playing) mpris_->player().toggle();
}

void MprisPlayerAdaptor::Play() {
    if (!mpris_->player().state().playing) mpris_->player().toggle();
}

void MprisPlayerAdaptor::Seek(qlonglong offset) {
    PlayerActions& p = mpris_->player();
    p.seek(std::max<std::int64_t>(0, p.state().positionMs + offset / 1000));
}

void MprisPlayerAdaptor::SetPosition(const QDBusObjectPath&, qlonglong position) {
    mpris_->player().seek(position / 1000);
}

}  // namespace apollo::services
