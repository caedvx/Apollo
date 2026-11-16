// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/lyrics/lyrics_finder.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <regex>
#include <thread>

#include "apollo/error.hpp"
#include "apollo/lyrics/lrc.hpp"

namespace apollo {

namespace {

using Json = nlohmann::json;

constexpr const char* baseUrl = "https://lrclib.net/api/";
constexpr const char* userAgent = "Apollo/1.0 ( https://github.com/caedvx )";
constexpr std::size_t maxCleanTitleBytes = 1024;
constexpr int maxAttempts = 3;
constexpr double durationToleranceSec = 4;
constexpr double missingDurationSort = 99.0;

bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }

std::string trim(std::string_view s) {
    while (!s.empty() && isSpace(s.front())) s.remove_prefix(1);
    while (!s.empty() && isSpace(s.back())) s.remove_suffix(1);
    return std::string(s);
}

bool isBlank(const std::string& s) { return trim(s).empty(); }

bool success(int status) { return status >= 200 && status < 300; }

// A string field that is present, not blank and not the text "null".
std::optional<std::string> text(const Json& obj, const char* name) {
    auto it = obj.find(name);
    if (it == obj.end() || !it->is_string()) return std::nullopt;
    auto value = it->get<std::string>();
    if (isBlank(value) || value == "null") return std::nullopt;
    return value;
}

std::optional<double> number(const Json& obj, const char* name) {
    auto it = obj.find(name);
    if (it == obj.end() || !it->is_number()) return std::nullopt;
    return it->get<double>();
}

std::optional<Lyrics> lyricsOf(const Json& obj) {
    if (auto synced = text(obj, "syncedLyrics")) return lrc::parse(*synced);
    if (auto plain = text(obj, "plainLyrics")) return lrc::plain(*plain);
    return std::nullopt;
}

// Decodes UTF-8 to code points; bytes that are not part of a valid sequence are dropped.
std::vector<char32_t> decodeUtf8(std::string_view s) {
    std::vector<char32_t> out;
    std::size_t i = 0;
    while (i < s.size()) {
        const auto b = static_cast<unsigned char>(s[i]);
        std::size_t len = 0;
        char32_t cp = 0;
        if (b < 0x80) {
            len = 1;
            cp = b;
        } else if ((b & 0xE0) == 0xC0) {
            len = 2;
            cp = b & 0x1F;
        } else if ((b & 0xF0) == 0xE0) {
            len = 3;
            cp = b & 0x0F;
        } else if ((b & 0xF8) == 0xF0) {
            len = 4;
            cp = b & 0x07;
        }
        bool valid = len != 0 && i + len <= s.size();
        for (std::size_t k = 1; valid && k < len; ++k) {
            const auto cont = static_cast<unsigned char>(s[i + k]);
            valid = (cont & 0xC0) == 0x80;
            cp = (cp << 6) | (cont & 0x3F);
        }
        constexpr char32_t minimum[] = {0, 0, 0x80, 0x800, 0x10000};
        valid = valid && cp >= minimum[len] && cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF);
        if (!valid) {
            ++i;
            continue;
        }
        out.push_back(cp);
        i += len;
    }
    return out;
}

void appendUtf8(std::string& out, char32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

bool inRange(char32_t cp, char32_t lo, char32_t hi) { return cp >= lo && cp <= hi; }

// Punctuation, symbols and spaces outside ASCII; everything else non-ASCII counts as a letter.
bool isNonAsciiSeparator(char32_t cp) {
    return inRange(cp, 0x80, 0xBF) || cp == 0xD7 || cp == 0xF7 || inRange(cp, 0x2000, 0x206F) ||
           inRange(cp, 0x3000, 0x3003) || inRange(cp, 0x3008, 0x3020) || inRange(cp, 0xFF00, 0xFF0F) ||
           inRange(cp, 0xFF1A, 0xFF20);
}

char32_t lowerNonAscii(char32_t cp) {
    if (inRange(cp, 0xC0, 0xDE)) return cp + 0x20;
    const bool upperIsEven = inRange(cp, 0x100, 0x137) || inRange(cp, 0x14A, 0x177);
    const bool upperIsOdd = inRange(cp, 0x139, 0x148) || inRange(cp, 0x179, 0x17E);
    if ((upperIsEven && cp % 2 == 0) || (upperIsOdd && cp % 2 == 1)) return cp + 1;
    if (cp == 0x178) return 0xFF;
    return cp;
}

}  // namespace

void realSleep(std::chrono::milliseconds duration) { std::this_thread::sleep_for(duration); }

LyricsFinder::LyricsFinder(SubsonicApi& api, LyricsHttp& http, LyricsStore& store,
                           std::function<void(std::chrono::milliseconds)> sleep,
                           std::chrono::milliseconds retryDelay)
    : api_(api), http_(http), store_(store), sleep_(std::move(sleep)), retryDelay_(retryDelay) {}

std::optional<Lyrics> LyricsFinder::cached(const std::string& songId) {
    auto entry = store_.get(songId);
    if (!entry) return std::nullopt;
    if (const auto* found = std::get_if<LyricsStore::Found>(&*entry)) return found->lyrics;
    return std::nullopt;
}

std::optional<Lyrics> LyricsFinder::lyrics(const Song& song) {
    const auto hit = store_.get(song.id);
    const LyricsStore::Found* found = hit ? std::get_if<LyricsStore::Found>(&*hit) : nullptr;
    if (found && (found->lyrics.synced || found->final)) return found->lyrics;
    if (hit && !found) return std::nullopt;
    std::optional<Lyrics> fromCache;
    if (found) fromCache = found->lyrics;

    std::optional<Lyrics> fromServer;
    try {
        fromServer = api_.getLyrics(song.id);
    } catch (const ApiError&) {
    }
    if (fromServer && fromServer->synced) {
        store_.put(song, LyricsStore::Found{*fromServer});
        return fromServer;
    }

    const auto online = lrclib(song);
    const std::optional<Lyrics> local = fromServer ? fromServer : fromCache;
    switch (online.kind) {
    case Online::Kind::Hit: {
        const Lyrics best = online.lyrics.synced ? online.lyrics : local.value_or(online.lyrics);
        store_.put(song, LyricsStore::Found{best});
        return best;
    }
    case Online::Kind::Missing:
        if (local) {
            store_.put(song, LyricsStore::Found{*local});
        } else {
            store_.put(song, LyricsStore::NotFound{});
        }
        return local;
    case Online::Kind::Unavailable:
        if (local) store_.put(song, LyricsStore::Found{*local, false});
        return local;
    }
    return local;
}

LyricsFinder::Online LyricsFinder::lrclib(const Song& song) {
    const auto title = cleanTitle(song.title);
    const auto artist = mainArtist(song.artist);
    bool unavailable = false;

    Params exactQuery{{"artist_name", artist}, {"track_name", title}};
    if (song.album) exactQuery.emplace_back("album_name", cleanTitle(*song.album));
    if (song.durationSec) exactQuery.emplace_back("duration", std::to_string(*song.durationSec));

    const auto exact = request("get", exactQuery);
    if (!exact) {
        unavailable = true;
    } else if (success(exact->status)) {
        const auto body = Json::parse(exact->body, nullptr, false);
        if (body.is_object()) {
            if (auto parsed = lyricsOf(body); parsed && parsed->synced) return {Online::Kind::Hit, *parsed};
        }
    } else if (exact->status != 404) {
        unavailable = true;
    }

    const auto found = request("search", {{"artist_name", artist}, {"track_name", title}});
    if (!found || !success(found->status)) {
        return {unavailable || !found || found->status != 404 ? Online::Kind::Unavailable : Online::Kind::Missing};
    }
    const auto results = Json::parse(found->body, nullptr, false);
    if (!results.is_array() || !std::ranges::all_of(results, [](const Json& r) { return r.is_object(); })) {
        return {Online::Kind::Unavailable};
    }

    const auto len = song.durationSec;
    const auto want = key(title);
    std::vector<const Json*> close;
    for (const auto& r : results) {
        const auto d = number(r, "duration");
        const auto t = key(cleanTitle(text(r, "trackName").value_or("")));
        const bool titleMatches = !t.empty() && (t == want || t.starts_with(want) || want.starts_with(t));
        const bool lengthMatches = !len || !d || std::abs(*d - *len) <= durationToleranceSec;
        if (titleMatches && lengthMatches) close.push_back(&r);
    }
    std::ranges::stable_sort(close, {}, [&](const Json* r) {
        const auto d = number(*r, "duration");
        return d ? std::abs(*d - len.value_or(0)) : missingDurationSort;
    });

    for (const auto* r : close) {
        if (auto synced = text(*r, "syncedLyrics")) return {Online::Kind::Hit, lrc::parse(*synced)};
    }
    for (const auto* r : close) {
        if (auto plain = text(*r, "plainLyrics")) return {Online::Kind::Hit, lrc::plain(*plain)};
    }
    return {unavailable ? Online::Kind::Unavailable : Online::Kind::Missing};
}

// GET on LRCLIB, retrying a busy server; nullopt when it stays unreachable.
std::optional<HttpResponse> LyricsFinder::request(const std::string& path, const Params& query) {
    const Params headers{{"User-Agent", userAgent}};
    for (int attempt = 0; attempt < maxAttempts; ++attempt) {
        std::optional<HttpResponse> res;
        try {
            res = http_.get(baseUrl + path, query, headers);
        } catch (const ApiError&) {
            res = std::nullopt;
        }
        if (res && res->status != 503 && res->status != 429) return res;
        if (attempt < maxAttempts - 1) sleep_(retryDelay_ * (attempt + 1));
    }
    return std::nullopt;
}

std::string LyricsFinder::cleanTitle(std::string_view title) {
    static const std::regex edition(
        R"(\s*[(\[][^)\]]*(remaster|remix|mono|stereo|version|edit|live|mix|deluxe|bonus|demo|feat|ft\.)[^)\]]*[)\]])",
        std::regex::icase);
    static const std::regex dashEdition(R"(\s+-\s+.*(remaster|version|mono|stereo|edit|live|mix).*$)",
                                        std::regex::icase);
    const std::string original(title);
    if (original.size() > maxCleanTitleBytes) return original;
    auto cleaned = std::regex_replace(original, edition, "");
    cleaned = trim(std::regex_replace(cleaned, dashEdition, ""));
    return cleaned.empty() ? original : cleaned;
}

std::string LyricsFinder::mainArtist(const std::optional<std::string>& artist) {
    const std::string a = artist.value_or("");
    std::size_t end = a.size();
    for (const std::string_view delimiter : {";", " feat.", " featuring ", " ft. "}) {
        end = std::min(end, a.find(delimiter));
    }
    return trim(std::string_view(a).substr(0, end));
}

std::string LyricsFinder::key(std::string_view text) {
    std::string out;
    for (const char32_t cp : decodeUtf8(text)) {
        if (cp < 0x80) {
            const char c = static_cast<char>(cp);
            if (c >= 'A' && c <= 'Z') {
                out += static_cast<char>(c + 32);
            } else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                out += c;
            } else if (c == '&') {
                out += "and";
            }
        } else if (!isNonAsciiSeparator(cp)) {
            appendUtf8(out, lowerNonAscii(cp));
        }
    }
    return out;
}

}  // namespace apollo
