// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/lyrics/word_lyrics_client.hpp"

#include <exception>
#include <utility>

#include <QUrl>
#include <nlohmann/json.hpp>

#include "apollo/services/exec/cancel.hpp"

namespace apollo::services {

void to_json(nlohmann::json& j, const WordRecord& r) {
    j = nlohmann::json{{"songId", r.songId}, {"status", r.status}};
    if (r.lyrics) j["lyrics"] = *r.lyrics;
    j["version"] = r.version;
}

void from_json(const nlohmann::json& j, WordRecord& r) {
    j.at("songId").get_to(r.songId);
    j.at("status").get_to(r.status);
    r.lyrics.reset();
    if (auto it = j.find("lyrics"); it != j.end() && !it->is_null()) r.lyrics = it->get<Lyrics>();
    j.at("version").get_to(r.version);
}

void from_json(const nlohmann::json& j, WordsResponse& r) {
    j.at("status").get_to(r.status);
    r.record.reset();
    if (auto it = j.find("record"); it != j.end() && !it->is_null()) r.record = it->get<WordRecord>();
}

std::string deriveWordLyricsUrl(const std::string& serverUrl) {
    const std::string host = QUrl(QString::fromStdString(serverUrl)).host().toStdString();
    return host == "localhost" || host == "127.0.0.1" ? "http://localhost:4534" : "https://" + host + ":8443";
}

WordLyricsClient::WordLyricsClient(std::string baseUrl, Auth auth) : baseUrl_(std::move(baseUrl)), auth_(std::move(auth)) {
    while (!baseUrl_.empty() && baseUrl_.back() == '/') baseUrl_.pop_back();
}

std::string WordLyricsClient::url(const std::string& action, const std::string& songId) const {
    return baseUrl_ + "/v1/" + action + "/" + QUrl::toPercentEncoding(QString::fromStdString(songId)).toStdString();
}

std::optional<WordsResponse> WordLyricsClient::get(const std::string& songId) {
    try {
        HttpReply reply = http_.get(url("words", songId), auth_ ? auth_() : Pairs{});
        if (reply.status < 200 || reply.status > 299) return std::nullopt;
        return nlohmann::json::parse(reply.body).get<WordsResponse>();
    } catch (const std::exception&) {
        // A cancelled HTTP call throws the same ApiError as a network failure; only the first must escape.
        throwIfStopped();
        return std::nullopt;
    }
}

void WordLyricsClient::prioritise(const std::string& songId) {
    try {
        http_.send({.method = "POST", .url = url("priority", songId), .query = auth_ ? auth_() : Pairs{}});
    } catch (const std::exception&) {
        throwIfStopped();
    }
}

}  // namespace apollo::services
