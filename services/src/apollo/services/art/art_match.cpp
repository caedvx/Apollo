// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/art/art_match.hpp"

#include <algorithm>
#include <array>
#include <regex>
#include <set>

#include <nlohmann/json.hpp>

#include "apollo/text.hpp"

namespace apollo::services::art_match {

namespace {

using Json = nlohmann::json;

/// std::regex recurses per character, so a very long server string could overflow the stack; real titles and
/// names are far shorter than this.
constexpr std::size_t MAX_REGEX_INPUT = 512;

std::string capped(std::string_view s) { return std::string(s.substr(0, MAX_REGEX_INPUT)); }

const std::regex& editionNote() {
    static const std::regex re(R"(\s*[(\[][^)\]]*[)\]])");
    return re;
}

bool isSingle(const std::string& name) {
    static const std::regex re(R"(\s-\s(single|ep)$)", std::regex::icase);
    std::string_view tail = name;  // the suffix is all that matters, so cap from the front
    if (tail.size() > MAX_REGEX_INPUT) tail.remove_prefix(tail.size() - MAX_REGEX_INPUT);
    return std::regex_search(tail.begin(), tail.end(), re);
}

std::optional<std::string> str(const Json& object, const char* key) {
    auto it = object.find(key);
    if (it == object.end() || !it->is_string()) return std::nullopt;
    return it->get<std::string>();
}

int score(const Json& group) {
    auto it = group.find("score");
    if (it == group.end()) return 0;
    if (it->is_number_integer()) return it->get<int>();
    if (it->is_string()) {
        try {
            return std::stoi(it->get<std::string>());
        } catch (const std::exception&) {
            return 0;
        }
    }
    return 0;
}

/// The array under `key`, or an empty array when the body is not JSON or has no such array.
Json arrayIn(std::string_view body, const char* key) {
    Json root = Json::parse(body.begin(), body.end(), nullptr, false);
    if (!root.is_object()) return Json::array();
    auto it = root.find(key);
    if (it == root.end() || !it->is_array()) return Json::array();
    return *it;
}

void replaceAll(std::string& s, std::string_view from, std::string_view to) {
    for (auto pos = s.find(from); pos != std::string::npos; pos = s.find(from, pos + to.size())) {
        s.replace(pos, from.size(), to);
    }
}

bool contains(const std::vector<std::string>& list, const std::string& value) {
    return std::ranges::find(list, value) != list.end();
}

}  // namespace

std::string norm(std::string_view s) {
    static const std::regex singleSuffix(R"(\s+-\s+(single|ep)$)");
    static const std::regex notAlnum("[^a-z0-9]+");
    std::string out = ascii::lowerAscii(capped(s));
    out = std::regex_replace(out, editionNote(), "");
    out = std::regex_replace(out, singleSuffix, "");
    replaceAll(out, "&", " and ");
    out = std::regex_replace(out, notAlnum, " ");
    out = std::string(ascii::trim(out));
    if (out.starts_with("the ")) out.erase(0, 4);
    return out;
}

std::vector<std::string> titles(std::string_view album) {
    static const std::regex yearPrefix(R"(^\d{4}\.\s*)");
    const std::string shortAlbum = capped(album);
    std::string base = std::regex_replace(shortAlbum, yearPrefix, "");
    base = std::string(ascii::trim(std::regex_replace(base, editionNote(), "")));
    if (base.empty()) base = shortAlbum;

    std::vector<std::string> parts;
    std::string_view rest = base;
    while (true) {
        auto cut = rest.find(" / ");
        std::string part(ascii::trim(rest.substr(0, cut)));
        if (!part.empty()) parts.push_back(part);
        if (cut == std::string_view::npos) break;
        rest.remove_prefix(cut + 3);
    }

    std::vector<std::string> out{base};
    if (parts.size() > 1) {
        for (const auto& part : parts) {
            if (!contains(out, part)) out.push_back(part);
        }
    }
    return out;
}

std::vector<std::string> artists(const std::optional<std::string>& artist) {
    // the old app's split with several delimiters: at each position the first delimiter that fits wins.
    static constexpr std::array<std::string_view, 5> delimiters{"•", ";", " feat. ", " featuring ", " ft. "};
    std::string_view text = artist ? std::string_view(*artist) : std::string_view();
    std::vector<std::string> out;
    auto keep = [&](std::string_view piece) {
        std::string name(ascii::trim(piece));
        if (!name.empty() && !contains(out, name)) out.push_back(name);
    };
    std::size_t start = 0;
    std::size_t i = 0;
    while (i < text.size()) {
        auto hit = std::ranges::find_if(delimiters, [&](std::string_view d) { return text.substr(i).starts_with(d); });
        if (hit == delimiters.end()) {
            ++i;
            continue;
        }
        keep(text.substr(start, i - start));
        i += hit->size();
        start = i;
    }
    keep(text.substr(start));
    return out;
}

std::optional<std::string> itunes(std::string_view body, std::string_view album, const std::vector<std::string>& artists) {
    std::set<std::string> wants;
    for (const auto& title : titles(album)) wants.insert(norm(title));
    std::vector<std::string> names;
    for (const auto& artist : artists) {
        std::string n = norm(artist);
        if (!n.empty()) names.push_back(n);
    }

    const Json results = arrayIn(body, "results");
    std::optional<int> bestRank;
    const Json* best = nullptr;
    for (const Json& r : results) {
        if (!r.is_object()) continue;
        auto title = str(r, "collectionName");
        if (!title) continue;
        std::string artist = norm(str(r, "artistName").value_or(""));
        if (artist.empty()) continue;  // "" is inside every name, so it would match any artist
        std::vector<std::string> by;
        for (const auto& n : names) {
            if (artist == n || artist.find(n) != std::string::npos || n.find(artist) != std::string::npos) by.push_back(n);
        }
        if (by.empty()) continue;

        std::string t = norm(*title);
        int rank = 0;
        if (wants.contains(t)) {
            rank = 0;
        } else if (std::ranges::any_of(by, [&](const std::string& n) {
                       return std::ranges::any_of(wants, [&](const std::string& w) { return t == n + " " + w; });
                   })) {
            rank = 1;
        } else {
            continue;
        }
        if (isSingle(*title)) rank += 2;
        if (!bestRank || rank < *bestRank) {
            bestRank = rank;
            best = &r;
        }
    }
    if (!best) return std::nullopt;
    auto artwork = str(*best, "artworkUrl100");
    if (!artwork) return std::nullopt;
    replaceAll(*artwork, "100x100bb", "1500x1500bb");
    return artwork;
}

std::vector<std::string> releaseGroups(std::string_view body, std::string_view album, std::string_view coverArtArchive) {
    std::set<std::string> wants;
    for (const auto& title : titles(album)) wants.insert(norm(title));

    std::vector<Json> groups;
    for (const Json& g : arrayIn(body, "release-groups")) {
        if (g.is_object() && score(g) >= 90 && wants.contains(norm(str(g, "title").value_or("")))) groups.push_back(g);
    }
    std::ranges::stable_sort(groups, std::ranges::greater{}, score);

    std::vector<std::string> out;
    for (const Json& g : groups) {
        if (auto id = str(g, "id")) out.push_back(std::string(coverArtArchive) + "/release-group/" + *id + "/front-1200");
    }
    return out;
}

}  // namespace apollo::services::art_match
