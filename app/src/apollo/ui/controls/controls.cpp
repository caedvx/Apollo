// SPDX-License-Identifier: AGPL-3.0-or-later
// Stub: Plan 3 Task A replaces this file.
#include "apollo/ui/controls/controls.hpp"

namespace apollo::ui {

ThinSlider::ThinSlider(UiContext&, QQuickItem* parent) : QQuickItem(parent) {}
void ThinSlider::setValue(double) {}
double ThinSlider::value() const { return 0; }
void ThinSlider::setColors(const QColor&, const QColor&) {}
PillButton::PillButton(UiContext&, const QString&, bool, const QString&, QQuickItem* parent) : Pressable(parent) {}
void PillButton::setText(const QString&) {}
void PillButton::setColors(const QColor&, const QColor&) {}
IconButton::IconButton(UiContext&, const QString&, const QString&, QQuickItem* parent, double, double) : Pressable(parent) {}
void IconButton::setIcon(const QString&) {}
void IconButton::setTint(const QColor&) {}
void IconButton::setSelected(bool, bool) {}
PlayButton::PlayButton(UiContext&, double, QQuickItem* parent) : Pressable(parent) {}
void PlayButton::setPlaying(bool) {}
Hairline::Hairline(QQuickItem* parent) : QQuickItem(parent) {}
Switch::Switch(UiContext&, QQuickItem* parent) : Pressable(parent) {}
void Switch::setChecked(bool) {}
bool Switch::checked() const { return false; }
NumberBox::NumberBox(UiContext&, const QString&, QQuickItem* parent) : QQuickItem(parent) {}
void NumberBox::setValue(double) {}
Segmented::Segmented(UiContext&, const QStringList&, QQuickItem* parent) : QQuickItem(parent) {}
void Segmented::setSelected(int) {}
TextField::TextField(UiContext&, const QString&, bool, QQuickItem* parent) : QQuickItem(parent) {}
QString TextField::text() const { return {}; }
void TextField::setText(const QString&) {}
void TextField::focusField() {}

}  // namespace apollo::ui
