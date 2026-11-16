// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <mutex>
#include <optional>

#include "apollo/taste/taste_sync.hpp"

namespace apollo::services {

/// Keeps the taste snapshot in one JSON file (taste.json in the cache dir). A missing or bad file loads as nullopt;
/// a failed save is ignored, as the next one rewrites everything.
class FileTasteCache : public TasteCache {
public:
    explicit FileTasteCache(std::filesystem::path file);

    std::optional<TasteSnapshot> load() override;
    void save(const TasteSnapshot& snapshot) override;

private:
    std::filesystem::path file_;
    std::mutex mutex_;
};

}  // namespace apollo::services
