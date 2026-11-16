// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/taste/taste_sync.hpp"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <vector>

#include "apollo/error.hpp"

namespace apollo {

std::int64_t currentTimeMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

TasteSync::TasteSync(SubsonicApi& api, TasteCache& cache, Clock clock)
    : api_(api), cache_(cache), clock_(std::move(clock)) {
    if (auto loaded = cache_.load()) {
        current_ = TasteState{std::move(loaded->entries)};
        members_ = std::move(loaded->members);
        membersAt_ = loaded->membersAtMs;
        dirty_ = true;
    }
}

// The lock is held across API calls on purpose: a pull and a record never interleave.
TasteState TasteSync::state() {
    std::scoped_lock lock{mutex_};
    if (clock_() - pulledAt_ > PULL_EVERY_MS) {
        try {
            pull();
        } catch (const ApiError&) {
            pulledAt_ = clock_();
        }
    }
    return current_;
}

void TasteSync::record(const std::function<TasteState(const TasteState&)>& change) {
    std::scoped_lock lock{mutex_};
    current_ = change(current_);
    dirty_ = true;
    save();
}

void TasteSync::flush() {
    std::scoped_lock lock{mutex_};
    if (!dirty_) return;
    try {
        pull();
        push();
        dirty_ = false;
    } catch (const ApiError&) {
    }
}

void TasteSync::pull() {
    const auto lists = api_.getPlaylists();
    const auto found = std::ranges::find(lists, BURIED_PLAYLIST, &Playlist::name);
    if (found == lists.end()) {
        playlistId_.reset();
    } else {
        playlistId_ = found->id;
        const auto full = api_.getPlaylist(found->id);
        std::set<std::string> remoteMembers;
        for (const auto& s : full.songs) remoteMembers.insert(s.id);
        const auto& comment = full.playlist.comment ? full.playlist.comment : found->comment;
        auto merged = merge(current_, decodeWire(comment ? std::optional<std::string_view>{*comment} : std::nullopt));
        const auto now = clock_();
        if (members_) {
            for (const auto& id : *members_) {
                if (remoteMembers.contains(id)) continue;
                const auto it = merged.entries().find(id);
                if (it == merged.entries().end()) continue;
                const auto decayed = merged.decayed(id, now);
                const bool stillHeld = it->second.banned || (decayed ? decayed->skip : 0.0) >= taste_rules::BURY_AT;
                if (stillHeld && it->second.updatedMs <= membersAt_) merged = merged.reset(id);
            }
        }
        current_ = std::move(merged);
        members_ = remoteMembers;
        membersAt_ = now;
        foreign_.clear();
        for (const auto& id : remoteMembers) {
            if (!current_.entries().contains(id)) foreign_.insert(id);
        }
    }
    pulledAt_ = clock_();
    save();
}

void TasteSync::push() {
    const auto now = clock_();
    current_ = current_.compacted(now);
    std::set<std::string> want;
    for (const auto& id : current_.buried(now)) want.insert(id);
    for (const auto& id : current_.bannedIds()) want.insert(id);
    for (const auto& id : foreign_) {
        if (!current_.entries().contains(id)) want.insert(id);
    }
    const std::vector<std::string> wanted{want.begin(), want.end()};
    const auto comment = encodeWire(current_);
    std::string id;
    if (playlistId_) {
        id = *playlistId_;
        api_.replacePlaylistSongs(id, wanted);
    } else {
        api_.createPlaylist(std::string{BURIED_PLAYLIST}, wanted);
        const auto lists = api_.getPlaylists();
        const auto created = std::ranges::find(lists, BURIED_PLAYLIST, &Playlist::name);
        if (created == lists.end()) throw ApiError{"playlist not found after creating it"};
        id = created->id;
    }
    UpdatePlaylist update;
    update.comment = comment;
    api_.updatePlaylist(id, update);
    playlistId_ = id;
    members_ = want;
    membersAt_ = now;
    save();
}

void TasteSync::save() {
    cache_.save(TasteSnapshot{current_.entries(), members_.value_or(std::set<std::string>{}), membersAt_});
}

}  // namespace apollo
