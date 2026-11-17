// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>

#include "apollo/aligner/align_record.hpp"

namespace apollo::aligner {

/// Milliseconds since the epoch; tests pass a fake one.
using Clock = std::function<std::int64_t()>;
std::int64_t systemMillis();

/// One JSON file per song in `dir` (`<songId>.json`, unsafe characters replaced by '_'), read fresh on every
/// get so the files stay the single source of truth. An in-memory index from match key to song id lets a
/// re-tagged or re-added song pick up its old record. All methods are thread-safe.
class RecordStore {
public:
    /// Creates `dir` if needed and indexes the records already in it. Throws ApiError when it can't.
    explicit RecordStore(std::filesystem::path dir, int alignVersion = CURRENT_ALIGN_VERSION,
                         Clock clock = systemMillis);

    int alignVersion() const { return alignVersion_; }

    std::optional<AlignRecord> get(const std::string& songId) const;
    std::optional<AlignRecord> findByKey(const std::string& matchKey) const;
    /// Writes atomically (temp file, then rename). Throws ApiError when the file can't be written.
    void put(const AlignRecord& record);

    /// A record made from these exact lyrics and not outdated: the song's own, or one found by match key, which
    /// is then copied under the song's id. nullopt means the song needs aligning.
    std::optional<AlignRecord> isCurrent(const Song& song, const Lyrics& lyrics);

private:
    std::filesystem::path file(const std::string& songId) const;
    std::optional<AlignRecord> read(const std::filesystem::path& file) const;
    void putLocked(const AlignRecord& record);

    std::filesystem::path dir_;
    int alignVersion_;
    Clock clock_;
    mutable std::mutex mutex_;
    std::map<std::string, std::string> songByKey_;
};

}  // namespace apollo::aligner
