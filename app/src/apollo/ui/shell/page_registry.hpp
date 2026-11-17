// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "apollo/ui/shell/pages.hpp"

namespace apollo::ui {

struct PageEnv;

/// The app's pages, one line per destination in page_registry.cpp; anything without a page yet gets a
/// PlaceholderPage. `env` must outlive the factory.
PageFactory makePages(PageEnv& env);

}  // namespace apollo::ui
