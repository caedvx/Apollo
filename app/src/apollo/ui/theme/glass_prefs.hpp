// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>
#include <string>

namespace apollo::ui {

/// How the floating chrome looks and moves; the user switches between these in Settings.
enum class GlassStyle { Frosted, Balanced, Liquid };

/// The live glass settings. Glass, selectors and transitions read these and follow changed().
class GlassPrefs : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    GlassStyle style() const { return style_; }
    bool reduceMotion() const { return reduceMotion_; }
    bool liquid() const { return style_ == GlassStyle::Liquid; }
    bool frosted() const { return style_ == GlassStyle::Frosted; }
    void set(GlassStyle style, bool reduceMotion);

    /// Config's glassStyle string ("Frosted", "Balanced", "Liquid"); anything else is Balanced.
    static GlassStyle parse(const std::string& name);
    static const char* name(GlassStyle style);

signals:
    void changed();

private:
    GlassStyle style_ = GlassStyle::Balanced;
    bool reduceMotion_ = false;
};

}  // namespace apollo::ui
