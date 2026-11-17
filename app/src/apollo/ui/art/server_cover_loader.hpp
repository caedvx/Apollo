// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QHash>
#include <QImage>
#include <QSet>
#include <QString>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <list>
#include <optional>
#include <string>

#include "apollo/services/exec/executor.hpp"
#include "apollo/services/net/http.hpp"
#include "apollo/ui/art/cover_loader.hpp"

namespace apollo {
class SubsonicApi;
}
namespace apollo::services {
class HiResArt;
}

namespace apollo::ui {

/// Covers from the server (`SubsonicApi::coverArtUrl`), or from HiResArt's saved file for large sizes (>= 500 px,
/// as the old app's rememberCoverUrl). Three layers: decoded images in memory (LRU by bytes), the fetched bytes
/// on disk under `diskDir`, then the network. Fetching, disk and decoding run on worker threads.
class ServerCoverLoader : public CoverLoader {
    Q_OBJECT

public:
    /// The bytes at `url`, or nullopt on any failure. Runs on a worker thread. The default uses HttpClient.
    using Fetch = std::function<std::optional<std::string>(const std::string& url)>;

    static constexpr qsizetype DEFAULT_MEMORY_BYTES = 96LL * 1024 * 1024;
    /// A failed cover is not asked for again until this has passed.
    static constexpr std::chrono::seconds RETRY_AFTER{30};

    /// `hiRes` may be null; `diskDir` empty turns the disk layer off. `api` and `hiRes` must outlive the loader.
    ServerCoverLoader(SubsonicApi& api, services::HiResArt* hiRes, std::filesystem::path diskDir, Fetch fetch = {},
                      QObject* parent = nullptr);
    ~ServerCoverLoader() override;

    QImage get(const QString& coverArt, int sizePx) override;

    /// Tells HiResArt which album a cover belongs to, so it can look for a better one. Call where album and artist
    /// are known (album pages, Now Playing); covers already shown large reload once the better file lands.
    void describe(const QString& coverArt, const QString& album, const QString& artist) override;

    void setMemoryLimit(qsizetype bytes);
    qsizetype memoryBytes() const { return memoryBytes_; }
    /// Blocks until every load started so far has finished on the workers (tests).
    void drain();

private:
    struct Key {
        QString cover;
        int size;
        bool operator==(const Key&) const = default;
    };
    friend size_t qHash(const Key& key, size_t seed) { return qHashMulti(seed, key.cover, key.size); }

    struct Entry {
        Key key;
        QImage image;
        bool hiRes;
    };

    struct Result {
        QImage image;
        bool hiRes = false;
    };

    void start(const Key& key);
    /// Worker thread. `hiResOnly` stops after the HiResArt step.
    Result load(const Key& key, const std::string& serverUrl, bool hiResOnly);
    void finish(const Key& key, const Result& result);
    void insert(const Key& key, const QImage& image, bool hiRes);
    void trim();
    void recheckHiRes();

    SubsonicApi& api_;
    services::HiResArt* hiRes_;
    std::filesystem::path diskDir_;
    Fetch fetch_;
    services::HttpClient http_;

    // UI thread only.
    std::list<Entry> lru_;  // most recent first
    QHash<Key, std::list<Entry>::iterator> index_;
    QSet<Key> loading_;
    /// Covers already described: rows and tiles rebind often, the lookup is wanted once.
    QSet<QString> described_;
    QHash<Key, std::chrono::steady_clock::time_point> failed_;
    qsizetype memoryBytes_ = 0;
    qsizetype memoryLimit_ = DEFAULT_MEMORY_BYTES;

    // Last, so its threads stop before the members their jobs use go away.
    services::Executor worker_{3};
};

/// Whether a cover id can be used as a file name: [A-Za-z0-9_.-], not empty, no "..".
bool isSafeCoverName(const QString& coverArt);

}  // namespace apollo::ui
