// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/art/hi_res_art.hpp"

#include <QBuffer>
#include <QByteArray>
#include <QImage>
#include <QImageReader>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>

#include <nlohmann/json.hpp>

#include "apollo/error.hpp"
#include "apollo/services/art/art_match.hpp"
#include "apollo/services/config/atomic_file.hpp"
#include "apollo/services/exec/cancel.hpp"
#include "apollo/text.hpp"

namespace apollo::services {

namespace {

using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;

bool isSuccess(int status) { return status >= 200 && status < 300; }

/// Pixel width of an encoded image, or 0 when it can't be read. The header usually gives the size without decoding.
int width(const std::string& bytes) {
    QByteArray data = QByteArray::fromRawData(bytes.data(), static_cast<qsizetype>(bytes.size()));
    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    QSize size = reader.size();
    if (size.isValid()) return size.width();
    QImage image = reader.read();
    return image.isNull() ? 0 : image.width();
}

/// The server's cover id becomes a file name, so only plain names are accepted: [A-Za-z0-9_.-]+ without "..".
/// Navidrome ids look like "al-abc123_5f0e".
bool isSafeName(const std::string& name) {
    if (name.empty() || name.find("..") != std::string::npos) return false;
    return std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' ||
               c == '-';
    });
}

/// Waits until `spacing` has passed since `last`, then returns the new "last".
Clock::time_point spaced(Clock::time_point last, std::chrono::milliseconds spacing) {
    auto wait = std::chrono::duration_cast<std::chrono::milliseconds>(last + spacing - Clock::now());
    if (wait.count() > 0) cancellableSleep(wait);
    return Clock::now();
}

std::string withoutQuotes(std::string s) {
    std::erase(s, '"');
    return s;
}

}  // namespace

HiResArt::HiResArt(ServerOriginal serverOriginal, std::filesystem::path dir, HiResArtEndpoints endpoints,
                   HiResArtTiming timing, QObject* parent)
    : QObject(parent),
      serverOriginal_(std::move(serverOriginal)),
      dir_(std::move(dir)),
      endpoints_(std::move(endpoints)),
      timing_(timing) {
    index_ = readIndex();
}

HiResArt::~HiResArt() { worker_.stop(); }

std::map<std::string, std::string> HiResArt::readIndex() const {
    std::ifstream in(dir_ / "index.json", std::ios::binary);
    if (!in) return {};
    std::stringstream text;
    text << in.rdbuf();
    Json root = Json::parse(text.str(), nullptr, false);
    if (!root.is_object()) return {};
    std::map<std::string, std::string> read;
    for (const auto& [key, value] : root.items()) {
        if (!value.is_string()) return {};  // like the the old app decoder: one bad entry and the whole file is ignored
        read[key] = value.get<std::string>();
    }
    return read;
}

void HiResArt::reloadIndex() {
    worker_.post([this] {
        std::map<std::string, std::string> merged = readIndex();
        {
            std::lock_guard lock(mutex_);
            // insert() leaves a key that is already there alone, so the file's entries win.
            merged.insert(index_.begin(), index_.end());
            index_ = merged;
        }
        writeFileAtomically(dir_ / "index.json", Json(merged).dump(4));
        emit versionChanged(++version_);
    });
}

void HiResArt::save(const std::string& cover, const std::string& status) {
    std::map<std::string, std::string> snapshot;
    {
        std::lock_guard lock(mutex_);
        index_[cover] = status;
        snapshot = index_;
    }
    writeFileAtomically(dir_ / "index.json", Json(snapshot).dump(4));
}

std::optional<std::string> HiResArt::status(const std::string& coverArt) const {
    std::lock_guard lock(mutex_);
    auto it = index_.find(coverArt);
    if (it == index_.end()) return std::nullopt;
    return it->second;
}

int HiResArt::version() const { return version_.load(); }

std::optional<std::string> HiResArt::model(const std::string& coverArt, const std::string& album,
                                           const std::optional<std::string>& artist) {
    if (!isSafeName(coverArt)) return std::nullopt;
    std::optional<std::string> current = status(coverArt);
    if (!current || *current == "none") {
        bool fresh = false;
        {
            std::lock_guard lock(mutex_);
            fresh = queued_.insert(coverArt).second;
        }
        if (fresh) worker_.post([this, coverArt, album, artist] { decide(coverArt, album, artist); });
        return std::nullopt;
    }
    if (*current == "native" || *current == NONE || !isSafeName(*current)) return std::nullopt;
    std::filesystem::path file = dir_ / *current;
    std::error_code error;
    if (!std::filesystem::exists(file, error)) return std::nullopt;
    return "file://" + std::filesystem::absolute(file, error).string();
}

std::optional<std::string> HiResArt::bytes(const std::string& url) {
    HttpReply reply;
    try {
        reply = http_.get(url);
    } catch (const ApiError&) {
        throwIfStopped();
        interrupted_ = true;
        return std::nullopt;
    }
    if (isSuccess(reply.status)) return std::move(reply.body);
    if (reply.status != 404) interrupted_ = true;
    return std::nullopt;
}

std::optional<std::string> HiResArt::text(const std::string& url, const Pairs& query, const Pairs& headers) {
    for (int attempt = 0; attempt < 3; ++attempt) {
        std::optional<HttpReply> reply;
        try {
            reply = http_.get(url, query, headers);
        } catch (const ApiError&) {
            throwIfStopped();
        }
        if (reply && isSuccess(reply->status)) return std::move(reply->body);
        if (reply && reply->status != 503 && reply->status != 429 && reply->status != 403) {
            interrupted_ = reply->status != 404 || interrupted_;
            return std::nullopt;
        }
        if (attempt < 2) cancellableSleep(timing_.retryDelay * (attempt + 1));
    }
    interrupted_ = true;
    return std::nullopt;
}

void HiResArt::decide(const std::string& cover, const std::string& album, const std::optional<std::string>& artist) {
    interrupted_ = false;
    std::optional<std::string> original = bytes(serverOriginal_(cover));
    if (!original) return;
    int have = width(*original);
    if (have >= MIN_PX) {
        save(cover, "native");
        return;
    }

    std::vector<std::string> artists = art_match::artists(artist);
    std::vector<std::string> titles = art_match::titles(album);
    std::string lead = artists.empty() ? std::string() : artists.front();

    struct Search {
        std::string term;
        std::optional<std::string> attribute;
        std::string title;
    };
    std::vector<Search> searches;
    for (const auto& title : titles) searches.push_back({lead + " " + title, std::nullopt, title});
    searches.push_back({titles.front(), "albumTerm", titles.front()});

    auto better = [&](const std::string& url) -> std::optional<std::string> {
        auto image = bytes(url);
        if (image && width(*image) > have) return image;
        return std::nullopt;
    };

    std::optional<std::string> found;
    for (const auto& search : searches) {
        auto url = itunes(search.term, search.attribute, search.title, artists);
        if (!url) continue;
        found = better(*url);
        if (found) break;
    }
    if (!found) {
        for (const auto& url : musicBrainz(titles, lead.empty() ? std::nullopt : std::optional(lead))) {
            found = better(url);
            if (found) break;
        }
    }
    if (!found) {
        if (!interrupted_) save(cover, NONE);
        return;
    }
    std::string name = cover + ".jpg";
    writeFileAtomically(dir_ / name, *found);
    save(cover, name);
    emit versionChanged(++version_);
}

std::optional<std::string> HiResArt::itunes(const std::string& term, const std::optional<std::string>& attribute,
                                            const std::string& album, const std::vector<std::string>& artists) {
    lastItunes_ = spaced(lastItunes_, timing_.itunesSpacing);
    Pairs query{{"term", std::string(ascii::trim(term))}, {"entity", "album"}, {"limit", "10"}};
    if (attribute) query.emplace_back("attribute", *attribute);
    auto body = text(endpoints_.itunes, query, {});
    if (!body) return std::nullopt;
    return art_match::itunes(*body, album, artists);
}

std::vector<std::string> HiResArt::musicBrainz(const std::vector<std::string>& titles,
                                               const std::optional<std::string>& artist) {
    std::vector<std::string> out;
    for (const auto& album : titles) {
        lastMb_ = spaced(lastMb_, timing_.mbSpacing);
        std::string query = "releasegroup:\"" + withoutQuotes(album) + "\"";
        if (artist) query += " AND artist:\"" + withoutQuotes(*artist) + "\"";
        auto body = text(endpoints_.musicBrainz, {{"query", query}, {"fmt", "json"}, {"limit", "5"}},
                         {{"User-Agent", "Apollo/1.0 ( https://github.com/caedvx )"}});
        if (!body) continue;
        for (auto& url : art_match::releaseGroups(*body, album, endpoints_.coverArtArchive)) {
            if (std::ranges::find(out, url) == out.end()) out.push_back(std::move(url));
        }
    }
    return out;
}

}  // namespace apollo::services
