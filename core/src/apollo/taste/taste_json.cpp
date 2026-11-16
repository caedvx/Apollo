// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/taste/taste_json.hpp"

#include <nlohmann/json.hpp>

namespace apollo {
namespace {

using Json = nlohmann::ordered_json;

// Invalid UTF-8 in an id is replaced rather than thrown on, so saving never fails.
std::string dumpJson(const Json& j) { return j.dump(-1, ' ', false, Json::error_handler_t::replace); }

// Mirrors the old app encodeDefaults = false: default values are left out.
Json entryToJson(const TasteEntry& e) {
    Json j = Json::object();
    if (e.skip != 0.0) j["s"] = e.skip;
    if (e.play != 0.0) j["p"] = e.play;
    j["t"] = e.updatedMs;
    if (e.artistId) j["a"] = *e.artistId;
    if (e.banned) j["b"] = true;
    return j;
}

Json entriesToJson(const TasteState::Entries& entries) {
    Json j = Json::object();
    for (const auto& [id, e] : entries) j[id] = entryToJson(e);
    return j;
}

// A bad type or a missing "t" fails the whole document, as in the old app.
std::optional<TasteEntry> entryFromJson(const Json& j) {
    if (!j.is_object()) return std::nullopt;
    TasteEntry e;
    auto t = j.find("t");
    if (t == j.end() || !t->is_number_integer()) return std::nullopt;
    e.updatedMs = t->get<std::int64_t>();
    for (auto [key, target] : {std::pair{"s", &e.skip}, std::pair{"p", &e.play}}) {
        auto it = j.find(key);
        if (it == j.end()) continue;
        if (!it->is_number()) return std::nullopt;
        *target = it->get<double>();
    }
    if (auto it = j.find("a"); it != j.end() && !it->is_null()) {
        if (!it->is_string()) return std::nullopt;
        e.artistId = it->get<std::string>();
    }
    if (auto it = j.find("b"); it != j.end()) {
        if (!it->is_boolean()) return std::nullopt;
        e.banned = it->get<bool>();
    }
    return e;
}

std::optional<TasteState::Entries> entriesFromJson(const Json& j) {
    if (!j.is_object()) return std::nullopt;
    TasteState::Entries out;
    for (auto it = j.begin(); it != j.end(); ++it) {
        auto e = entryFromJson(it.value());
        if (!e) return std::nullopt;
        out[it.key()] = std::move(*e);
    }
    return out;
}

}  // namespace

std::string snapshotToJson(const TasteSnapshot& snapshot) {
    Json j = Json::object();
    j["entries"] = entriesToJson(snapshot.entries);
    j["members"] = Json(snapshot.members);
    if (snapshot.membersAtMs != 0) j["membersAtMs"] = snapshot.membersAtMs;
    return dumpJson(j);
}

std::optional<TasteSnapshot> snapshotFromJson(std::string_view text) {
    Json j = Json::parse(text.begin(), text.end(), nullptr, false);
    if (!j.is_object()) return std::nullopt;
    auto entries = j.find("entries");
    auto members = j.find("members");
    if (entries == j.end() || members == j.end() || !members->is_array()) return std::nullopt;
    TasteSnapshot out;
    auto parsed = entriesFromJson(*entries);
    if (!parsed) return std::nullopt;
    out.entries = std::move(*parsed);
    for (const auto& m : *members) {
        if (!m.is_string()) return std::nullopt;
        out.members.insert(m.get<std::string>());
    }
    if (auto at = j.find("membersAtMs"); at != j.end()) {
        if (!at->is_number_integer()) return std::nullopt;
        out.membersAtMs = at->get<std::int64_t>();
    }
    return out;
}

std::string encodeWire(const TasteState& state) {
    Json j = Json::object();
    if (!state.entries().empty()) j["e"] = entriesToJson(state.entries());
    return dumpJson(j);
}

TasteState decodeWire(std::optional<std::string_view> comment) {
    if (!comment) return {};
    Json j = Json::parse(comment->begin(), comment->end(), nullptr, false);
    if (!j.is_object()) return {};
    if (auto v = j.find("v"); v != j.end() && !v->is_number_integer()) return {};
    auto e = j.find("e");
    if (e == j.end()) return {};
    auto entries = entriesFromJson(*e);
    return entries ? TasteState(std::move(*entries)) : TasteState();
}

TasteState merge(const TasteState& local, const TasteState& remote) {
    TasteState::Entries out = local.entries();
    for (const auto& [id, r] : remote.entries()) {
        auto it = out.find(id);
        if (it == out.end() || it->second.updatedMs < r.updatedMs) out[id] = r;
    }
    return TasteState(std::move(out));
}

}  // namespace apollo
