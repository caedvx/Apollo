// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "apollo/model/models.hpp"
#include "apollo/services/api/player_state.hpp"

namespace apollo::services {

/// What the UI and MPRIS can ask of the player. Lives on the UI thread; every method returns at once.
class PlayerActions : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    virtual PlayerState state() const = 0;
    virtual void playQueue(const std::vector<Song>& songs, int startIndex) = 0;
    virtual void mixFromCurrent() = 0;
    virtual void mixFrom(const std::string& seedId, SeedType type, const std::optional<std::string>& label) = 0;
    virtual void toggle() = 0;
    virtual void next() = 0;
    virtual void previous() = 0;
    virtual void seek(std::int64_t ms) = 0;
    virtual void jumpTo(int index) = 0;
    /// Inserts right after the current song.
    virtual void playNext(const std::vector<Song>&) {}
    /// Appends to the end of the queue.
    virtual void enqueue(const std::vector<Song>&) {}
    /// 0-100; 100 leaves samples untouched.
    virtual void setVolume(int percent) = 0;

signals:
    /// state() changed; read it again.
    void stateChanged();
    /// A short confirmation to show the listener, e.g. after a mix lands.
    void notice(const QString& text);
};

}  // namespace apollo::services
