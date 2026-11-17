// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/shell/page_registry.hpp"

#include "apollo/ui/shell/page_env.hpp"

namespace apollo::ui {

PageFactory makePages(PageEnv& env) {
    return [&env, placeholder = placeholderPages()](const Dest& dest, QQuickItem* parent) -> Page* {
        // Add a page with one line: include its header above and return it here, e.g.
        //     case Dest::Kind::Home: return new HomePage(env, parent);
        // Album, Artist and Playlist pages read the id from dest.id.
        switch (dest.kind) {
            default: break;
        }
        (void)env;
        return placeholder(dest, parent);
    };
}

}  // namespace apollo::ui
