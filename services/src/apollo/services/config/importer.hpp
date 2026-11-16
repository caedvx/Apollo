// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <string>

#include "apollo/services/config/paths.hpp"

namespace apollo::services {

/// True when `to` has no config.json yet, so the first launch should import from the old app.
bool isFirstLaunch(const DataDirs& to);

/// Copies config.json and eq/ from `from.config`, and taste.json, artists.json, covers/, lyrics/, word-lyrics/ from
/// `from.cache`, overwriting what `to` has. Each file it replaces is first copied, with the same layout, to
/// `import-backup-<yyyyMMdd-HHmmss>/` inside `to.config` or `to.cache`. Missing items are skipped; a failed item
/// doesn't stop the rest.
/// Returns one line, e.g. "Imported config.json, eq (2 files), taste.json" or "Nothing to import".
std::string importLegacy(const DataDirs& from, const DataDirs& to);

}  // namespace apollo::services
