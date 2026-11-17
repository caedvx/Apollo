// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>

#include "apollo/eq/eq_profile.hpp"
#include "apollo/ui/library/widgets.hpp"

namespace apollo::ui {

struct UiContext;
class Icon;
class IconButton;
class NumberBox;
class RoundedRect;
class Switch;
class Text;

/// A profile in the list (EqScreen ProfileRow): a check when it is in use for this output, glass behind it while
/// it is in use or being edited, bold when in use. Right click asks for the profile menu.
class ProfileRow : public ContextPressable {
    Q_OBJECT

public:
    explicit ProfileRow(QQuickItem* parent = nullptr);

    void setLabel(const QString& label);
    const QString& label() const;
    /// In use for the current output (the check, semibold).
    void setSelected(bool selected);
    bool selected() const { return selected_; }
    /// Open in the editor (glass behind it).
    void setEditing(bool editing);
    bool editing() const { return editing_; }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void restyle();
    void layout();

    bool selected_ = false;
    bool editing_ = false;
    RoundedRect* fill_;
    Icon* check_;
    Text* label_;
};

/// One filter as a row of controls (EqScreen FilterRow): its number, an on/off switch, the type (click to cycle),
/// frequency, gain and Q boxes, and a remove button. Edits come out as the whole changed filter.
class FilterRow : public Pressable {
    Q_OBJECT

public:
    /// Column widths and the gap between them (the old app: 26 for the number, then 46, 64, 112, 96, 84, 10 apart).
    static constexpr double NUMBER_W = 26;
    static constexpr double SWITCH_W = 46;
    static constexpr double TYPE_W = 64;
    static constexpr double FREQ_W = 112;
    static constexpr double GAIN_W = 96;
    static constexpr double Q_W = 84;
    static constexpr double GAP = 10;

    FilterRow(UiContext& ui, QQuickItem* parent = nullptr);

    void setFilter(int index, const EqFilter& filter);
    const EqFilter& filter() const { return filter_; }

    // The controls, for tests.
    Switch* enabledSwitch() const { return switch_; }
    Pressable* typeChip() const { return type_; }
    NumberBox* fcBox() const { return fc_; }
    NumberBox* gainBox() const { return gain_; }
    NumberBox* qBox() const { return q_; }
    IconButton* removeButton() const { return remove_; }

signals:
    void changed(const EqFilter& filter);
    void removeClicked();

private:
    EqFilter filter_{};
    Text* number_;
    Switch* switch_;
    Pressable* type_;
    Text* typeLabel_;
    NumberBox* fc_;
    NumberBox* gain_;
    NumberBox* q_;
    IconButton* remove_;
};

}  // namespace apollo::ui
