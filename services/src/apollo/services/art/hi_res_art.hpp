// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "apollo/services/exec/executor.hpp"
#include "apollo/services/net/http.hpp"

namespace apollo::services {

/// Where HiResArt looks things up; tests point these at a FakeHttpServer.
struct HiResArtEndpoints {
    std::string itunes = "https://itunes.apple.com/search";
    std::string musicBrainz = "https://musicbrainz.org/ws/2/release-group/";
    std::string coverArtArchive = "https://coverartarchive.org";
};

struct HiResArtTiming {
    std::chrono::milliseconds itunesSpacing{3'200};
    std::chrono::milliseconds mbSpacing{1'100};
    std::chrono::milliseconds retryDelay{2'000};
};

/// High-res covers for albums whose server art is under MIN_PX: Apple's catalogue first, then
/// MusicBrainz + Cover Art Archive. Each cover is decided once and remembered in `dir`/index.json;
/// a lookup cut short by a busy or unreachable service is left undecided and tried again next launch.
/// Lookups run one at a time on the object's own worker thread; `model` is safe to call from the UI thread.
class HiResArt : public QObject {
    Q_OBJECT

public:
    static constexpr int MIN_PX = 1000;
    /// A miss under the current matcher; plain "none" from older matchers is looked up again.
    static constexpr const char* NONE = "none:2";

    using ServerOriginal = std::function<std::string(const std::string& coverArt)>;

    HiResArt(ServerOriginal serverOriginal, std::filesystem::path dir, HiResArtEndpoints endpoints = {},
             HiResArtTiming timing = {}, QObject* parent = nullptr);
    /// Stops the worker: a lookup in flight is cancelled and left undecided.
    ~HiResArt() override;

    /// A "file://" URL of the better cover once there is one; nullopt means "use the server's art". The first call
    /// for an undecided cover queues its lookup. An id that isn't a plain file name ([A-Za-z0-9_.-], no "..") is
    /// never looked up.
    std::optional<std::string> model(const std::string& coverArt, const std::string& album,
                                     const std::optional<std::string>& artist);
    /// Goes up each time a new cover file is saved.
    int version() const;
    /// The index entry for a cover: "native", NONE, a file name, or nullopt when undecided.
    std::optional<std::string> status(const std::string& coverArt) const;
    /// Reads index.json again after something else (an import) replaced it: its entries win, decisions it lacks are
    /// kept, and the result is saved. Runs on the worker after the lookups already queued; versionChanged() follows.
    void reloadIndex();

signals:
    /// Emitted from the worker thread; receivers on the UI thread get it queued.
    void versionChanged(int version);

private:
    std::map<std::string, std::string> readIndex() const;
    void save(const std::string& cover, const std::string& status);
    void decide(const std::string& cover, const std::string& album, const std::optional<std::string>& artist);
    std::optional<std::string> bytes(const std::string& url);
    std::optional<std::string> text(const std::string& url, const Pairs& query, const Pairs& headers);
    std::optional<std::string> itunes(const std::string& term, const std::optional<std::string>& attribute,
                                      const std::string& album, const std::vector<std::string>& artists);
    std::vector<std::string> musicBrainz(const std::vector<std::string>& titles, const std::optional<std::string>& artist);

    ServerOriginal serverOriginal_;
    std::filesystem::path dir_;
    HiResArtEndpoints endpoints_;
    HiResArtTiming timing_;
    HttpClient http_;

    mutable std::mutex mutex_;
    std::map<std::string, std::string> index_;
    std::set<std::string> queued_;
    std::atomic<int> version_ = 0;

    // Worker-thread only.
    /// Set when a lookup failed for reasons other than "not there", so a miss isn't recorded.
    bool interrupted_ = false;
    std::chrono::steady_clock::time_point lastItunes_{};
    std::chrono::steady_clock::time_point lastMb_{};

    // Last, so it stops and joins before the members its jobs use are destroyed.
    Executor worker_;
};

}  // namespace apollo::services
