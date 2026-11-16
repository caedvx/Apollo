// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/taste/taste.hpp"

#include <algorithm>

namespace apollo {

Taste& noTaste() {
    static NoTaste instance;
    return instance;
}

LearningTaste::LearningTaste(TasteSync& sync, Post post, Clock clock)
    : sync_(sync), post_(std::move(post)), clock_(std::move(clock)) {}

std::vector<Song> LearningTaste::rank(const std::vector<Song>& candidates, int count) {
    const auto state = sync_.state();
    const auto now = clock_();
    std::vector<Song> changed;
    for (const auto& s : candidates) {
        const auto it = state.entries().find(s.id);
        const bool wasBanned = it != state.entries().end() && it->second.banned;
        if ((s.userRating == 1) != wasBanned) changed.push_back(s);
    }
    if (changed.empty()) return taste_rules::rank(candidates, state, now, count);
    sync_.record([&](const TasteState& st) {
        TasteState out = st;
        for (const auto& s : changed) out = out.banned(s.id, now, s.userRating == 1, s.artistId);
        return out;
    });
    return taste_rules::rank(candidates, sync_.state(), now, count);
}

std::unordered_set<std::string> LearningTaste::boosted(const std::vector<Song>& candidates) {
    return taste_rules::boosted(candidates, sync_.state(), clock_());
}

void LearningTaste::picked(const std::vector<std::string>& ids) {
    std::scoped_lock lock{picksMutex_};
    picks_.insert(ids.begin(), ids.end());
}

void LearningTaste::handQueued(const std::vector<std::string>& ids) {
    std::scoped_lock lock{picksMutex_};
    for (const auto& id : ids) picks_.erase(id);
}

bool LearningTaste::isPicked(const std::string& id) {
    std::scoped_lock lock{picksMutex_};
    return picks_.contains(id);
}

void LearningTaste::skipped(const Song& song) {
    const auto now = clock_();
    post_([this, id = song.id, artistId = song.artistId, now] {
        sync_.record([&](const TasteState& st) { return st.skipped(id, now, artistId); });
    });
}

void LearningTaste::playedThrough(const Song& song) {
    const auto now = clock_();
    post_([this, id = song.id, artistId = song.artistId, now] {
        sync_.record([&](const TasteState& st) { return st.played(id, now, artistId); });
    });
}

}  // namespace apollo
