// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QFont>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <functional>
#include <vector>

#include "apollo/ui/scene/pressable.hpp"

namespace apollo::ui {
class Tween;
}

namespace apollo::ui::lyrics {

class RowText;

/// One row of the lyrics list (LyricsView FocusLines item): a line, the "♪" of a break, or the gap of a blank
/// unsynced line. Animates its own size, brightness and blur towards what setFocus asks, and tells the list through
/// `resized` whenever its height changes. A click seeks (the list connects `clicked`).
class LyricRow : public Pressable {
    Q_OBJECT

public:
    enum class Kind { Line, Break, Spacer };

    LyricRow(Kind kind, const QString& text, std::function<void()> resized, QQuickItem* parent);
    ~LyricRow() override;

    Kind kind() const { return kind_; }
    /// The words of the row, split on whitespace.
    const QStringList& words() const { return words_; }

    /// How wide the row is, the size multiplier (1.2 expanded) and whether rows are centred. Re-flows the words.
    void setLook(double width, double scale, bool centred);
    /// `active`: the focus row (28 px, bold, bright). `blur` in px. `dimmed`: inactive rows are see-through
    /// (synced lyrics). Animated over motion::MOVE unless `animate` is false.
    void setFocus(bool active, double blur, bool dimmed, bool animate);
    bool active() const { return active_; }

    /// How far each word is sung, for the active line; empty draws the line plain.
    void setFills(std::vector<float> fills);
    const std::vector<float>& fills() const { return fills_; }
    /// The alpha of a pulsing break note (1 when still).
    void setPulse(double alpha);
    /// The list's edge fade at this row.
    void setMask(double mask);

    /// Current font size in px (animated).
    double fontSize() const;
    /// Where each word sits, relative to the row.
    std::vector<QRectF> wordBoxes() const;

private:
    void relayout();
    void restyle();

    Kind kind_;
    QStringList words_;
    std::function<void()> resized_;
    RowText* text_;
    Tween* emphasis_;  // 0 resting, 1 the focus
    Tween* blur_;
    double width_ = 0;
    double scale_ = 1;
    bool centred_ = false;
    bool active_ = false;
    bool dimmed_ = false;
    double pulse_ = 1;
    std::vector<float> fills_;
};

}  // namespace apollo::ui::lyrics
