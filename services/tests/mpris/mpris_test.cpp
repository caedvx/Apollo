// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDeadlineTimer>
#include <QStringList>
#include <QVariantMap>
#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "apollo/services/mpris/mpris.hpp"

using namespace apollo;
using namespace apollo::services;

namespace {

class FakePlayer : public PlayerActions {
public:
    FakePlayer() {
        song.id = "s1";
        song.title = "Come Together";
        song.artist = "The Beatles";
        song.artistId = "ar1";
        song.album = "Abbey Road";
        song.albumId = "al1";
        song.durationSec = 259;
        song.track = 1;
        song.discNumber = 1;
        song.suffix = "flac";
        song.samplingRate = 44100;
        song.bitDepth = 16;
        state_.queue = {song};
        state_.index = 0;
        state_.playing = true;
        state_.durationMs = 259'000;
    }

    PlayerState state() const override { return state_; }
    void setState(PlayerState s) {
        state_ = std::move(s);
        emit stateChanged();
    }

    void playQueue(const std::vector<Song>&, int) override {}
    void mixFromCurrent() override {}
    void mixFrom(const std::string&, SeedType, const std::optional<std::string>&) override {}
    void toggle() override { calls.push_back("toggle"); }
    void next() override { calls.push_back("next"); }
    void previous() override { calls.push_back("previous"); }
    void seek(std::int64_t ms) override { calls.push_back("seek:" + std::to_string(ms)); }
    void jumpTo(int) override {}
    void setVolume(int percent) override { calls.push_back("volume:" + std::to_string(percent)); }

    Song song;
    std::vector<std::string> calls;

private:
    PlayerState state_;
};

std::string uniqueSuffix() { return "apollotest_" + std::to_string(QCoreApplication::applicationPid()); }

QString busName() { return QStringLiteral("org.mpris.MediaPlayer2.") + QString::fromStdString(uniqueSuffix()); }

// The service lives on this thread, so calls must spin the event loop while they wait (BlockWithGui).
QDBusMessage call(const QString& iface, const QString& method, const QVariantList& args = {}) {
    QDBusMessage msg = QDBusMessage::createMethodCall(busName(), Mpris::OBJECT_PATH, iface, method);
    msg.setArguments(args);
    return QDBusConnection::sessionBus().call(msg, QDBus::BlockWithGui, 5000);
}

QVariant prop(const QString& name, const QString& iface = Mpris::PLAYER_IFACE) {
    QDBusMessage reply = call(QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"), {iface, name});
    REQUIRE(reply.type() == QDBusMessage::ReplyMessage);
    return reply.arguments().at(0).value<QDBusVariant>().variant();
}

QVariantMap metadata() { return qdbus_cast<QVariantMap>(prop(QStringLiteral("Metadata"))); }

void pumpUntil(const std::function<bool()>& done) {
    QDeadlineTimer deadline(3000);
    while (!done() && !deadline.hasExpired()) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
}

}  // namespace

class ChangeRecorder : public QObject {
    Q_OBJECT

public:
    std::vector<QVariantMap> changes;

public slots:
    void onChanged(const QString&, const QVariantMap& changed, const QStringList&) { changes.push_back(changed); }
};

bool noBus() { return !QDBusConnection::sessionBus().isConnected(); }

TEST_CASE("bus controls and metadata", "[mpris]") {
    if (noBus()) SKIP("no D-Bus session bus available");
    FakePlayer player;
    Mpris mpris(player, uniqueSuffix());
    REQUIRE(mpris.registered());

    REQUIRE(prop(QStringLiteral("PlaybackStatus")).toString() == "Playing");
    QVariantMap meta = metadata();
    REQUIRE(meta.value("xesam:title").toString() == "Come Together");
    REQUIRE(meta.value("xesam:artist").toStringList() == QStringList{"The Beatles"});
    REQUIRE(meta.value("xesam:album").toString() == "Abbey Road");
    REQUIRE(meta.value("mpris:length").userType() == QMetaType::LongLong);
    REQUIRE(meta.value("mpris:length").toLongLong() == 259'000'000);
    REQUIRE(meta.value("mpris:trackid").value<QDBusObjectPath>().path() == "/com/caedvx/apollo/track/s1");
    REQUIRE_FALSE(meta.contains("mpris:artUrl"));

    call(Mpris::PLAYER_IFACE, QStringLiteral("PlayPause"));
    call(Mpris::PLAYER_IFACE, QStringLiteral("Next"));
    REQUIRE(player.calls == std::vector<std::string>{"toggle", "next"});

    REQUIRE(prop(QStringLiteral("Volume")).toDouble() == 1.0);
    call(QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Set"),
         {QString(Mpris::PLAYER_IFACE), QStringLiteral("Volume"), QVariant::fromValue(QDBusVariant(0.5))});
    REQUIRE(player.calls.back() == "volume:50");
}

TEST_CASE("transport calls follow the playing state", "[mpris]") {
    if (noBus()) SKIP("no D-Bus session bus available");
    FakePlayer player;
    PlayerState s = player.state();
    s.positionMs = 10'000;
    player.setState(s);
    Mpris mpris(player, uniqueSuffix());
    REQUIRE(mpris.registered());

    call(Mpris::PLAYER_IFACE, QStringLiteral("Play"));  // already playing: nothing
    call(Mpris::PLAYER_IFACE, QStringLiteral("Pause"));
    call(Mpris::PLAYER_IFACE, QStringLiteral("Seek"), {QVariant::fromValue(qlonglong{-3'000'000})});
    call(Mpris::PLAYER_IFACE, QStringLiteral("Seek"), {QVariant::fromValue(qlonglong{-60'000'000})});
    call(Mpris::PLAYER_IFACE, QStringLiteral("SetPosition"),
         {QVariant::fromValue(QDBusObjectPath("/com/caedvx/apollo/track/s1")), QVariant::fromValue(qlonglong{42'000'000})});
    REQUIRE(player.calls == std::vector<std::string>{"toggle", "seek:7000", "seek:0", "seek:42000"});
    REQUIRE(prop(QStringLiteral("Position")).toLongLong() == 10'000'000);
}

TEST_CASE("empty queue reads as stopped with no track", "[mpris]") {
    if (noBus()) SKIP("no D-Bus session bus available");
    FakePlayer player;
    player.setState(PlayerState{});
    Mpris mpris(player, uniqueSuffix());
    REQUIRE(mpris.registered());

    REQUIRE(prop(QStringLiteral("PlaybackStatus")).toString() == "Stopped");
    QVariantMap meta = metadata();
    REQUIRE(meta.size() == 1);
    REQUIRE(meta.value("mpris:trackid").value<QDBusObjectPath>().path() == Mpris::NO_TRACK);
}

TEST_CASE("root properties, cover URL and raise", "[mpris]") {
    if (noBus()) SKIP("no D-Bus session bus available");
    FakePlayer player;
    player.song.coverArt = "al-1";
    player.song.id = "tr-1 é";
    PlayerState s = player.state();
    s.queue = {player.song};
    s.durationMs = 0;
    player.setState(s);
    int raised = 0;
    Mpris mpris(
        player, uniqueSuffix(), [](const std::string& id) { return std::optional<std::string>("http://art/" + id); },
        [&] { ++raised; });
    REQUIRE(mpris.registered());

    REQUIRE(prop(QStringLiteral("Identity"), Mpris::ROOT_IFACE).toString() == "Apollo");
    REQUIRE(prop(QStringLiteral("DesktopEntry"), Mpris::ROOT_IFACE).toString() == "apollo");
    REQUIRE(prop(QStringLiteral("CanRaise"), Mpris::ROOT_IFACE).toBool());
    REQUIRE_FALSE(prop(QStringLiteral("CanQuit"), Mpris::ROOT_IFACE).toBool());
    call(Mpris::ROOT_IFACE, QStringLiteral("Raise"));
    REQUIRE(raised == 1);

    QVariantMap meta = metadata();
    REQUIRE(meta.value("mpris:artUrl").toString() == "http://art/al-1");
    REQUIRE(meta.value("mpris:length").toLongLong() == 259'000'000);
    REQUIRE(meta.value("mpris:trackid").value<QDBusObjectPath>().path() == "/com/caedvx/apollo/track/tr_1__");
}

QString trackIdFor(FakePlayer& player, const std::string& id) {
    PlayerState s = player.state();
    s.queue.at(0).id = id;
    player.setState(s);
    return metadata().value("mpris:trackid").value<QDBusObjectPath>().path();
}

TEST_CASE("track ids map per UTF-16 unit and are never empty", "[mpris]") {
    if (noBus()) SKIP("no D-Bus session bus available");
    FakePlayer player;
    Mpris mpris(player, uniqueSuffix());
    REQUIRE(mpris.registered());

    // U+1F3B5 is one code point but two UTF-16 units, so it becomes "__" like the the old app regex.
    REQUIRE(trackIdFor(player, "a\U0001F3B5b") == "/com/caedvx/apollo/track/a__b");
    REQUIRE(trackIdFor(player, "") == "/com/caedvx/apollo/track/_");
}

TEST_CASE("volume writes are clamped and non-finite ones ignored", "[mpris]") {
    if (noBus()) SKIP("no D-Bus session bus available");
    FakePlayer player;
    Mpris mpris(player, uniqueSuffix());
    REQUIRE(mpris.registered());

    auto setVolume = [](double v) {
        call(QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Set"),
             {QString(Mpris::PLAYER_IFACE), QStringLiteral("Volume"), QVariant::fromValue(QDBusVariant(v))});
    };
    setVolume(2.5);
    setVolume(-1.0);
    setVolume(std::numeric_limits<double>::quiet_NaN());
    setVolume(std::numeric_limits<double>::infinity());
    REQUIRE(player.calls == std::vector<std::string>{"volume:100", "volume:0"});
}

TEST_CASE("SetPosition ignores a stale track id and out-of-range positions", "[mpris]") {
    if (noBus()) SKIP("no D-Bus session bus available");
    FakePlayer player;
    Mpris mpris(player, uniqueSuffix());
    REQUIRE(mpris.registered());

    auto setPosition = [](const char* path, qlonglong us) {
        call(Mpris::PLAYER_IFACE, QStringLiteral("SetPosition"),
             {QVariant::fromValue(QDBusObjectPath(path)), QVariant::fromValue(us)});
    };
    setPosition("/com/caedvx/apollo/track/other", 1'000'000);
    setPosition("/com/caedvx/apollo/track/s1", -1);
    setPosition("/com/caedvx/apollo/track/s1", 259'000'001);
    setPosition("/com/caedvx/apollo/track/s1", 259'000'000);
    REQUIRE(player.calls == std::vector<std::string>{"seek:259000"});
}

TEST_CASE("state changes emit PropertiesChanged", "[mpris]") {
    if (noBus()) SKIP("no D-Bus session bus available");
    FakePlayer player;
    Mpris mpris(player, uniqueSuffix());
    REQUIRE(mpris.registered());
    ChangeRecorder recorder;
    REQUIRE(QDBusConnection::sessionBus().connect(busName(), Mpris::OBJECT_PATH,
                                                  QStringLiteral("org.freedesktop.DBus.Properties"),
                                                  QStringLiteral("PropertiesChanged"), &recorder,
                                                  SLOT(onChanged(QString, QVariantMap, QStringList))));
    // Let the match rule and name-owner lookup settle before the signals go out.
    prop(QStringLiteral("PlaybackStatus"));

    PlayerState s = player.state();
    s.positionMs = 5'000;  // position alone sends nothing
    player.setState(s);
    s.playing = false;
    player.setState(s);
    s.volume = 40;
    player.setState(s);
    pumpUntil([&] { return recorder.changes.size() >= 2; });
    QCoreApplication::processEvents(QEventLoop::AllEvents, 100);

    REQUIRE(recorder.changes.size() == 2);
    REQUIRE(recorder.changes[0].value("PlaybackStatus").toString() == "Paused");
    REQUIRE(recorder.changes[0].contains("Metadata"));
    REQUIRE(recorder.changes[1].value("Volume").toDouble() == 0.4);
    QDBusConnection::sessionBus().disconnect(busName(), Mpris::OBJECT_PATH,
                                             QStringLiteral("org.freedesktop.DBus.Properties"),
                                             QStringLiteral("PropertiesChanged"), &recorder,
                                             SLOT(onChanged(QString, QVariantMap, QStringList)));
}

#include "mpris_test.moc"
