// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "apollo/services/api/player_actions.hpp"

namespace apollo::services {

/// Exposes the player on the session bus as org.mpris.MediaPlayer2.<busSuffix> for media keys and desktop widgets.
class Mpris : public QObject {
    Q_OBJECT

public:
    using CoverUrl = std::function<std::optional<std::string>(const std::string& coverArtId)>;

    static constexpr const char* OBJECT_PATH = "/org/mpris/MediaPlayer2";
    static constexpr const char* ROOT_IFACE = "org.mpris.MediaPlayer2";
    static constexpr const char* PLAYER_IFACE = "org.mpris.MediaPlayer2.Player";
    static constexpr const char* NO_TRACK = "/org/mpris/MediaPlayer2/TrackList/NoTrack";

    /// raise/quit are optional; without them CanRaise/CanQuit read false and the calls do nothing.
    explicit Mpris(PlayerActions& player, const std::string& busSuffix = "apollo", CoverUrl coverUrl = {},
                   std::function<void()> raise = {}, std::function<void()> quit = {}, QObject* parent = nullptr);
    ~Mpris() override;

    Mpris(const Mpris&) = delete;
    Mpris& operator=(const Mpris&) = delete;

    /// False when there is no session bus or the name could not be taken.
    bool registered() const { return registered_; }
    std::string busName() const { return busName_.toStdString(); }

    // Read by the D-Bus adaptors, from one state snapshot per call.
    PlayerActions& player() { return player_; }
    QString playbackStatus(const PlayerState& s) const;
    QVariantMap metadata(const PlayerState& s) const;
    bool isCurrentTrack(const PlayerState& s, const QString& trackPath) const;
    /// Length of the current track in ms, 0 when unknown or nothing is loaded.
    std::int64_t currentLengthMs(const PlayerState& s) const;
    bool canRaise() const { return static_cast<bool>(raise_); }
    bool canQuit() const { return static_cast<bool>(quit_); }
    void raise() const;
    void quit() const;

private:
    void onStateChanged();
    void sendPropertiesChanged(const QVariantMap& changed);

    PlayerActions& player_;
    CoverUrl coverUrl_;
    std::function<void()> raise_;
    std::function<void()> quit_;
    QString connectionName_;
    QString busName_;
    bool registered_ = false;

    // Last values sent, so PropertiesChanged only fires when they move.
    std::optional<std::string> lastId_;
    bool lastPlaying_ = false;
    std::int64_t lastDurationMs_ = 0;
    int lastVolume_ = 100;
};

}  // namespace apollo::services
