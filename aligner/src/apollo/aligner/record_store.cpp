// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/record_store.hpp"

#include <algorithm>
#include <chrono>
#include <system_error>
#include <utility>

#include "apollo/aligner/record_json.hpp"
#include "apollo/error.hpp"
#include "apollo/services/config/atomic_file.hpp"

namespace apollo::aligner {

namespace fs = std::filesystem;

std::int64_t systemMillis() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

RecordStore::RecordStore(fs::path dir, int alignVersion, Clock clock)
    : dir_(std::move(dir)), alignVersion_(alignVersion), clock_(std::move(clock)) {
    std::error_code error;
    fs::create_directories(dir_, error);
    if (error) throw ApiError{"Cannot create " + dir_.string() + ": " + error.message()};

    // When two records share a match key, the newest one wins.
    std::map<std::string, std::int64_t> newest;
    for (const fs::directory_entry& entry : fs::directory_iterator(dir_, error)) {
        if (entry.path().extension() != ".json") continue;
        const auto record = read(entry.path());
        if (!record) continue;
        const auto known = newest.find(record->matchKey);
        if (known == newest.end() || known->second < record->version) {
            newest[record->matchKey] = record->version;
            songByKey_[record->matchKey] = record->songId;
        }
    }
}

// the old app replaced every character outside [A-Za-z0-9._-] with '_'. the old runtime's regex works on code points, so a
// multi-byte UTF-8 sequence is one '_': write it for the lead byte and skip the continuation bytes (10xxxxxx).
fs::path RecordStore::file(const std::string& songId) const {
    std::string safe;
    for (const unsigned char c : songId) {
        const bool plain = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
                           c == '_' || c == '-';
        if (plain) safe += static_cast<char>(c);
        else if ((c & 0xC0) != 0x80) safe += '_';
    }
    return dir_ / (safe + ".json");
}

std::optional<AlignRecord> RecordStore::read(const fs::path& file) const {
    const auto text = services::readTextFile(file);
    if (!text) return std::nullopt;
    return parseRecord(*text);
}

std::optional<AlignRecord> RecordStore::get(const std::string& songId) const {
    std::lock_guard lock(mutex_);
    return read(file(songId));
}

std::optional<AlignRecord> RecordStore::findByKey(const std::string& matchKey) const {
    std::lock_guard lock(mutex_);
    const auto it = songByKey_.find(matchKey);
    if (it == songByKey_.end()) return std::nullopt;
    return read(file(it->second));
}

void RecordStore::put(const AlignRecord& record) {
    std::lock_guard lock(mutex_);
    putLocked(record);
}

void RecordStore::putLocked(const AlignRecord& record) {
    services::writeFileAtomically(file(record.songId), recordJson(record, Defaults::Omit));
    songByKey_[record.matchKey] = record.songId;
}

std::optional<AlignRecord> RecordStore::isCurrent(const Song& song, const Lyrics& lyrics) {
    const std::string hash = sourceHash(lyrics);
    auto usable = [&](const std::optional<AlignRecord>& r) {
        return r && r->sourceHash == hash && !outdated(*r, alignVersion_);
    };

    std::lock_guard lock(mutex_);
    if (auto own = read(file(song.id)); usable(own)) return own;

    const std::string key = matchKey(song);
    const auto indexed = songByKey_.find(key);
    if (indexed == songByKey_.end()) return std::nullopt;
    auto found = read(file(indexed->second));
    if (!usable(found)) return std::nullopt;

    // Same lyrics under a new id: keep the alignment, re-filed under this song.
    AlignRecord moved = *found;
    moved.songId = song.id;
    moved.matchKey = key;
    moved.version = std::max(found->version + 1, clock_());
    putLocked(moved);
    return moved;
}

}  // namespace apollo::aligner
