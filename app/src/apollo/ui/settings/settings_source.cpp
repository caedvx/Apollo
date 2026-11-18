// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/settings/settings_source.hpp"

#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"

namespace apollo::ui {

SettingsSource* SettingsSource::find(const PageEnv& env) {
    if (!env.shell) return nullptr;
    return env.shell->findChild<SettingsSource*>(QString(), Qt::FindDirectChildrenOnly);
}

}  // namespace apollo::ui
