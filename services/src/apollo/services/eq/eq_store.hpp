// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "apollo/eq/eq_profile.hpp"

namespace apollo::services {

/// One JSON file per profile under the config dir's `eq/`.
class EqStore {
public:
    explicit EqStore(std::filesystem::path dir);

    /// Every readable profile, sorted by lowercased name; unreadable files and ids other than [A-Za-z0-9-]+ are
    /// skipped.
    std::vector<EqProfile> list() const;
    std::optional<EqProfile> get(const std::string& id) const;
    /// Writes <id>.json.tmp then renames it over <id>.json. Throws std::filesystem::filesystem_error on failure,
    /// std::invalid_argument for an id that isn't [A-Za-z0-9-]+.
    void save(const EqProfile& profile) const;
    void remove(const std::string& id) const;
    void rename(const std::string& id, const std::string& name) const;
    /// Saves a copy named "<name> copy" under a new id. Throws std::runtime_error if `id` doesn't exist.
    EqProfile duplicate(const std::string& id) const;

private:
    std::filesystem::path dir_;
};

}  // namespace apollo::services
