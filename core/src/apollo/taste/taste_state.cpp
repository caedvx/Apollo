// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/taste/taste_state.hpp"

#include <algorithm>
#include <cmath>

namespace apollo {

std::optional<TasteEntry> TasteState::decayed(const std::string& id, std::int64_t nowMs) const {
    auto it = entries_.find(id);
    if (it == entries_.end()) return std::nullopt;
    TasteEntry e = it->second;
    const double f = taste_rules::decay(nowMs - e.updatedMs);
    e.skip *= f;
    e.play *= f;
    e.updatedMs = std::max(nowMs, e.updatedMs);
    return e;
}

namespace {

template <typename Change>
TasteState update(const TasteState& state, const std::string& id, std::int64_t nowMs,
                  std::optional<std::string> artistId, Change change) {
    TasteEntry fresh;
    fresh.updatedMs = nowMs;
    TasteEntry base = state.decayed(id, nowMs).value_or(fresh);
    if (artistId) base.artistId = std::move(artistId);
    change(base);
    TasteState::Entries next = state.entries();
    next[id] = std::move(base);
    return TasteState(std::move(next));
}

}  // namespace

TasteState TasteState::skipped(const std::string& id, std::int64_t nowMs, std::optional<std::string> artistId) const {
    return update(*this, id, nowMs, std::move(artistId), [](TasteEntry& e) { e.skip += 1.0; });
}

TasteState TasteState::played(const std::string& id, std::int64_t nowMs, std::optional<std::string> artistId) const {
    return update(*this, id, nowMs, std::move(artistId), [](TasteEntry& e) { e.play += 1.0; });
}

TasteState TasteState::banned(const std::string& id, std::int64_t nowMs, bool on, std::optional<std::string> artistId) const {
    auto it = entries_.find(id);
    const bool current = it != entries_.end() && it->second.banned;
    if (on == current) return *this;
    return update(*this, id, nowMs, std::move(artistId), [on](TasteEntry& e) { e.banned = on; });
}

TasteState TasteState::reset(const std::string& id) const {
    Entries next = entries_;
    next.erase(id);
    return TasteState(std::move(next));
}

std::unordered_set<std::string> TasteState::buried(std::int64_t nowMs) const {
    std::unordered_set<std::string> out;
    for (const auto& [id, entry] : entries_) {
        if (decayed(id, nowMs)->skip >= taste_rules::BURY_AT) out.insert(id);
    }
    return out;
}

std::unordered_set<std::string> TasteState::bannedIds() const {
    std::unordered_set<std::string> out;
    for (const auto& [id, entry] : entries_) {
        if (entry.banned) out.insert(id);
    }
    return out;
}

TasteState TasteState::compacted(std::int64_t nowMs) const {
    Entries next;
    for (const auto& [id, entry] : entries_) {
        const TasteEntry d = *decayed(id, nowMs);
        if (entry.banned || d.skip >= FADED || d.play >= FADED) next.emplace(id, entry);
    }
    return TasteState(std::move(next));
}

namespace taste_rules {

double decay(std::int64_t elapsedMs) {
    return std::pow(0.5, static_cast<double>(std::max<std::int64_t>(elapsedMs, 0)) / static_cast<double>(HALF_LIFE_MS));
}

std::vector<Song> rank(const std::vector<Song>& candidates, const TasteState& state, std::int64_t nowMs, int count) {
    const auto buried = state.buried(nowMs);
    const auto banned = state.bannedIds();

    std::unordered_map<std::string, int> buriedPerArtist;
    for (const auto& id : buried) {
        const auto& artist = state.entries().at(id).artistId;
        if (artist) ++buriedPerArtist[*artist];
    }
    auto isPenalised = [&](const Song& s) {
        if (!s.artistId) return false;
        auto it = buriedPerArtist.find(*s.artistId);
        return it != buriedPerArtist.end() && it->second >= ARTIST_PENALTY_FROM;
    };
    auto isBanned = [&](const Song& s) { return s.userRating == 1 || banned.contains(s.id); };

    std::vector<Song> kept;
    for (const auto& s : candidates) {
        if (!isBanned(s) && !buried.contains(s.id)) kept.push_back(s);
    }
    std::ranges::stable_sort(kept, {}, isPenalised);
    const auto limit = static_cast<std::size_t>(std::max(count, 0));
    if (kept.size() > limit) kept.resize(limit);
    if (kept.size() >= static_cast<std::size_t>(count / 2)) return kept;

    std::vector<Song> topUp;
    for (const auto& s : candidates) {
        if (!isBanned(s) && buried.contains(s.id)) topUp.push_back(s);
    }
    auto skipOf = [&](const Song& s) {
        auto d = state.decayed(s.id, nowMs);
        return d ? d->skip : 0.0;
    };
    std::ranges::stable_sort(topUp, {}, skipOf);
    kept.insert(kept.end(), topUp.begin(), topUp.end());
    if (kept.size() > limit) kept.resize(limit);
    return kept;
}

std::unordered_set<std::string> boosted(const std::vector<Song>& candidates, const TasteState& state, std::int64_t nowMs) {
    std::unordered_set<std::string> out;
    for (const auto& s : candidates) {
        auto d = state.decayed(s.id, nowMs);
        if (s.starred || (d && d->play > 0.0)) out.insert(s.id);
    }
    return out;
}

}  // namespace taste_rules
}  // namespace apollo
