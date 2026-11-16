// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStringList>
#include <QTemporaryDir>
#include <QVariant>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/services/exec/cancel.hpp"
#include "apollo/taste/taste.hpp"

namespace player_test {

/// Runs the event loop until cond holds; throws after the timeout so a failing wait ends the test.
inline void waitFor(const std::function<bool()>& cond, int timeoutMs = 10'000) {
    QElapsedTimer timer;
    timer.start();
    while (!cond()) {
        if (timer.elapsed() > timeoutMs) throw std::runtime_error("timed out waiting");
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

/// Keeps the event loop running for ms.
inline void delay(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

/// An mpv property value as text: maps and lists as compact JSON, scalars as Qt prints them.
inline std::string text(const QVariant& v) {
    if (v.metaType().id() == QMetaType::QVariantList)
        return QJsonDocument(QJsonArray::fromVariantList(v.toList())).toJson(QJsonDocument::Compact).toStdString();
    if (v.metaType().id() == QMetaType::QVariantMap)
        return QJsonDocument(QJsonObject::fromVariantMap(v.toMap())).toJson(QJsonDocument::Compact).toStdString();
    return v.toString().toStdString();
}

/// A sine tone as FLAC, made once per name with ffmpeg.
inline std::string tone(const std::string& name, double seconds, int rate) {
    static QTemporaryDir dir;
    static std::mutex mutex;
    std::lock_guard lock(mutex);
    const QString file = dir.path() + "/" + QString::fromStdString(name) + ".flac";
    if (!QFile::exists(file)) {
        const QString source = QString("sine=frequency=440:sample_rate=%1:duration=%2").arg(rate).arg(seconds);
        const int code = QProcess::execute(
            "ffmpeg", {"-loglevel", "error", "-f", "lavfi", "-i", source, "-c:a", "flac", file});
        if (code != 0) throw std::runtime_error("ffmpeg failed");
    }
    return file.toStdString();
}

inline apollo::Song song(const std::string& id) {
    apollo::Song s;
    s.id = id;
    s.title = "Title " + id;
    s.artist = "Artist";
    s.artistId = "ar1";
    s.durationSec = 2;
    s.suffix = "flac";
    s.samplingRate = 44100;
    s.bitDepth = 16;
    return s;
}

inline std::vector<apollo::Song> songs(const std::vector<std::string>& ids) {
    std::vector<apollo::Song> out;
    for (const auto& id : ids) out.push_back(song(id));
    return out;
}

/// Thread-safe: the player calls it from the UI thread and from its workers.
class Api : public apollo::SubsonicApi {
public:
    std::map<std::string, std::vector<apollo::Song>> similar;
    std::map<std::string, std::vector<apollo::Song>> similar2;
    std::atomic<int> similarCalls = 0;
    std::atomic<int> similarDelayMs = 0;

    std::vector<std::string> scrobbles() {
        std::lock_guard lock(mutex_);
        return scrobbles_;
    }

    void ping() override {}
    std::vector<apollo::Artist> getArtists() override { return {}; }
    apollo::ArtistWithAlbums getArtist(const std::string&) override { throw apollo::ApiError{"unused"}; }
    std::vector<apollo::Album> getAlbumList2(const std::string&, int, int) override { return {}; }
    apollo::AlbumWithSongs getAlbum(const std::string&) override { throw apollo::ApiError{"unused"}; }
    apollo::Song getSong(const std::string& id) override { return song(id); }
    apollo::SearchResult search3(const std::string&, int, int, int) override { return {}; }
    std::vector<apollo::Song> getSimilarSongs(const std::string& id, int count) override {
        ++similarCalls;
        if (id == "boom") throw std::logic_error("not an ApiError");
        if (similarDelayMs > 0) apollo::services::cancellableSleep(std::chrono::milliseconds(similarDelayMs.load()));
        return take(similar, id, count);
    }
    std::vector<apollo::Song> getSimilarSongs2(const std::string& artistId, int count) override {
        return take(similar2, artistId, count);
    }
    std::vector<apollo::Song> getRandomSongs(int) override { return {}; }
    void scrobble(const std::string& id, bool submission, std::optional<std::int64_t>) override {
        std::lock_guard lock(mutex_);
        scrobbles_.push_back(id + ":" + (submission ? "true" : "false"));
    }
    /// "bad..." ids have no URL at all; "X..." ids point at a file that does not exist.
    std::string streamUrl(const std::string& id) override {
        if (id.starts_with("bad")) throw apollo::ApiError{"no stream for " + id};
        if (id.starts_with("X")) return "/nonexistent/apollo-test/" + id + ".flac";
        const bool longOne = id == "long" || id.starts_with("L");
        return tone(id, longOne ? 8.0 : 2.0, id.starts_with("hi") ? 96000 : 44100);
    }
    std::string coverArtUrl(const std::string&, std::optional<int>) override { return ""; }

private:
    std::vector<apollo::Song> take(const std::map<std::string, std::vector<apollo::Song>>& m, const std::string& key,
                                   int count) {
        std::lock_guard lock(mutex_);
        auto it = m.find(key);
        if (it == m.end()) return {};
        const auto n = std::min<std::size_t>(it->second.size(), static_cast<std::size_t>(std::max(count, 0)));
        return {it->second.begin(), it->second.begin() + static_cast<std::ptrdiff_t>(n)};
    }

    std::mutex mutex_;
    std::vector<std::string> scrobbles_;
};

class RecordingTaste : public apollo::Taste {
public:
    std::vector<apollo::Song> rank(const std::vector<apollo::Song>& candidates, int) override { return candidates; }
    void picked(const std::vector<std::string>& ids) override {
        std::lock_guard lock(mutex_);
        picks_.insert(ids.begin(), ids.end());
    }
    void handQueued(const std::vector<std::string>& ids) override {
        std::lock_guard lock(mutex_);
        for (const auto& id : ids) picks_.erase(id);
    }
    bool isPicked(const std::string& id) override {
        std::lock_guard lock(mutex_);
        return picks_.contains(id);
    }
    void skipped(const apollo::Song& s) override {
        std::lock_guard lock(mutex_);
        events_.push_back("skip:" + s.id);
    }
    void playedThrough(const apollo::Song& s) override {
        std::lock_guard lock(mutex_);
        events_.push_back("play:" + s.id);
    }
    std::vector<std::string> events() {
        std::lock_guard lock(mutex_);
        return events_;
    }

private:
    std::mutex mutex_;
    std::unordered_set<std::string> picks_;
    std::vector<std::string> events_;
};

}  // namespace player_test
