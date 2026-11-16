// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/taste/file_taste_cache.hpp"

#include <exception>

#include "apollo/services/config/atomic_file.hpp"

namespace apollo::services {

FileTasteCache::FileTasteCache(std::filesystem::path file) : file_(std::move(file)) {}

std::optional<TasteSnapshot> FileTasteCache::load() {
    try {
        const auto text = readTextFile(file_);
        if (!text) return std::nullopt;
        return snapshotFromJson(*text);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

void FileTasteCache::save(const TasteSnapshot& snapshot) {
    std::scoped_lock lock{mutex_};
    try {
        writeFileAtomically(file_, snapshotToJson(snapshot));
    } catch (const std::exception&) {
    }
}

}  // namespace apollo::services
