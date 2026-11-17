// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>

#include "apollo/ui/scene/pressable.hpp"
#include "apollo/ui/shell/dest.hpp"

namespace apollo::ui {

class GlassPrefs;
class Icon;
class RoundedRect;
class Text;

/// The destinations in nav order: the rail items, then Settings.
const std::vector<RailItem>& navItems();

/// Sizes from AppShell, in logical pixels.
namespace navMetrics {
inline constexpr double TOP_HEIGHT = 52;
inline constexpr double TOP_PAD = 6;
inline constexpr double TOP_SPACING = 2;
inline constexpr double MARK = 24;
inline constexpr double MARK_PAD = 10;
inline constexpr double TAB_HEIGHT = 40;
inline constexpr double TAB_PAD = 14;
inline constexpr double TAB_ICON = 18;
inline constexpr double TAB_LABEL_GAP = 7;
inline constexpr double CAPSULE_WIDTH = 60;
inline constexpr double CAPSULE_RADIUS = 30;
inline constexpr double RAIL_PAD = 8;
inline constexpr double RAIL_SPACING = 4;
inline constexpr double RAIL_BUTTON = 44;
inline constexpr double RAIL_ICON = 22;
inline constexpr double RAIL_DIVIDER_PAD = 4;
}  // namespace navMetrics

/// One top-bar tab: icon plus an optional label, muted unless selected. No hover fill or squish (as in the old app).
class NavTab : public Pressable {
    Q_OBJECT

public:
    NavTab(const RailItem& item, QQuickItem* parent);
    void setSelected(bool selected);
    /// Search and Settings never show a label.
    void setLabel(bool shown);
    Dest::Kind kind() const { return kind_; }

private:
    void layout();

    Dest::Kind kind_;
    bool selected_ = false;
    bool labelShown_ = true;
    Icon* icon_;
    Text* label_;
};

/// One rail icon button (IconBtn 44/22, no selected fill): muted unless selected or hovered, a faint hover fill,
/// squish on press.
class RailButton : public Pressable {
    Q_OBJECT

public:
    RailButton(const RailItem& item, GlassPrefs& prefs, QQuickItem* parent);
    void setSelected(bool selected);
    Dest::Kind kind() const { return kind_; }

private:
    void restyle();

    Dest::Kind kind_;
    bool selected_ = false;
    RoundedRect* hover_;
    Icon* icon_;
};

/// The Apollo mark (the app's own vector, drawn white), for the start of the top bar.
class ApolloMark : public QQuickItem {
public:
    ApolloMark(double size, QQuickItem* parent);

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
};

}  // namespace apollo::ui
