// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/theme/glass_prefs.hpp"

namespace apollo::ui {

void GlassPrefs::set(GlassStyle style, bool reduceMotion) {
    if (style == style_ && reduceMotion == reduceMotion_) return;
    style_ = style;
    reduceMotion_ = reduceMotion;
    emit changed();
}

GlassStyle GlassPrefs::parse(const std::string& name) {
    if (name == "Frosted") return GlassStyle::Frosted;
    if (name == "Liquid") return GlassStyle::Liquid;
    return GlassStyle::Balanced;
}

const char* GlassPrefs::name(GlassStyle style) {
    switch (style) {
        case GlassStyle::Frosted: return "Frosted";
        case GlassStyle::Liquid: return "Liquid";
        case GlassStyle::Balanced: break;
    }
    return "Balanced";
}

}  // namespace apollo::ui
