// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/lyrics/lyric_row.hpp"

#include <QFontMetricsF>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSGClipNode>
#include <QSGGeometry>
#include <QSGOpacityNode>
#include <QSGTextNode>
#include <QSGTransformNode>
#include <QTextLayout>
#include <algorithm>
#include <cmath>
#include <numbers>

#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/lyrics/lyrics_timing.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui::lyrics {

namespace {

// Row padding (LyricsView: vertical 8, horizontal 4), the corner of its hover and the height of a blank line.
constexpr double PAD_X = 4;
constexpr double PAD_Y = 8;
constexpr double HOVER_RADIUS = 8;
constexpr double SPACER = 12;

// Blur is drawn as the text plus six faint copies on a small ring around it: a few cheap text nodes whose offsets
// can move every frame, instead of rendering the row into a texture and filtering it.
constexpr int RING = 6;
constexpr double RING_RADIUS = 0.8;   // of the blur radius
constexpr double RING_ALPHA = 0.12;   // each copy, at full blur
constexpr double CENTRE_FADE = 0.6;   // the sharp copy gives up this much at full blur
// Swept words: glyphs may reach a little past their advance, so the outer clip edges get this much room.
constexpr double OVERHANG = 3;

QFont lineFont(double size, bool bold) {
    QFont font = type::title();
    font.setPointSizeF(size * 0.75);
    font.setWeight(bold ? QFont::Bold : QFont::DemiBold);
    return font;
}

QSGClipNode* makeClip() {
    auto* clip = new QSGClipNode;
    clip->setIsRectangular(true);
    clip->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), 4));
    clip->setFlag(QSGNode::OwnsGeometry);
    return clip;
}

void clipTo(QSGClipNode* clip, const QRectF& rect) {
    clip->setClipRect(rect);
    QSGGeometry::updateRectGeometry(clip->geometry(), rect);
    clip->markDirty(QSGNode::DirtyGeometry);
}

}  // namespace

/// Draws a row's words: plain (with the ring of copies while blurred), or swept, each word cut in two by clip
/// rectangles, the sung part bright and the rest at DIM. Only the clip edges and ring offsets change from frame to
/// frame; the text nodes are rebuilt only when the words, font or kind of drawing change.
class RowText : public QQuickItem {
public:
    explicit RowText(QQuickItem* parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

    void setWords(const QStringList& words, const std::vector<QRectF>& boxes, const QFont& font, double lineHeight) {
        words_ = words;
        boxes_ = boxes;
        font_ = font;
        lineHeight_ = lineHeight;
        rebuild_ = true;
        update();
    }
    void setFills(const std::vector<float>& fills) {
        if (fills.empty() != fills_.empty()) rebuild_ = true;
        fills_ = fills;
        update();
    }
    void setBlur(double px) {
        if ((px > 0.1) != (blur_ > 0.1)) rebuild_ = true;
        blur_ = px;
        update();
    }

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override {
        if (!old || rebuild_) {
            delete old;
            old = build();
            rebuild_ = false;
        }
        if (swept()) {
            for (std::size_t i = 0; i < clips_.size() && i < boxes_.size(); ++i) {
                const QRectF& box = boxes_[i];
                const double p = i < fills_.size() ? std::clamp<double>(fills_[i], 0, 1) : 0;
                const double cut = box.left() + box.width() * p;
                const double right = box.right() + OVERHANG;
                const QRectF tall(box.left() - OVERHANG, box.top() - OVERHANG, 0, box.height() + 2 * OVERHANG);
                clipTo(clips_[i].bright, QRectF(tall.left(), tall.top(), (p >= 1 ? right : cut) - tall.left(), tall.height()));
                clipTo(clips_[i].dim, QRectF(cut, tall.top(), p >= 1 ? 0 : right - cut, tall.height()));
            }
        } else {
            const double t = std::clamp(blur_ / FAR_BLUR, 0.0, 1.0);
            for (std::size_t i = 0; i < ghosts_.size(); ++i) {
                QMatrix4x4 m;
                if (i > 0) {
                    const double angle = 2 * std::numbers::pi * static_cast<double>(i - 1) / RING;
                    const double r = blur_ * RING_RADIUS;
                    m.translate(static_cast<float>(r * std::cos(angle)), static_cast<float>(r * std::sin(angle)));
                }
                ghosts_[i].move->setMatrix(m);
                ghosts_[i].fade->setOpacity(i == 0 ? 1 - CENTRE_FADE * t : RING_ALPHA * t);
            }
        }
        return old;
    }

private:
    struct Ghost {
        QSGTransformNode* move;
        QSGOpacityNode* fade;
    };
    struct Halves {
        QSGClipNode* bright;
        QSGClipNode* dim;
    };

    bool swept() const { return !fills_.empty(); }

    QSGTextNode* textNode(const QColor& color, int only = -1) {
        QSGTextNode* node = window()->createTextNode();
        node->setColor(color);
        node->setRenderType(QSGTextNode::QtRendering);
        const double dy = (lineHeight_ - QFontMetricsF(font_).height()) / 2;
        for (int i = 0; i < words_.size() && i < static_cast<int>(boxes_.size()); ++i) {
            if (only >= 0 && i != only) continue;
            QTextLayout layout(words_[i], font_);
            layout.beginLayout();
            layout.createLine().setLineWidth(1e6);
            layout.endLayout();
            const QRectF& box = boxes_[static_cast<std::size_t>(i)];
            node->addTextLayout(QPointF(box.x(), box.y() + dy), &layout);
        }
        return node;
    }

    QSGNode* build() {
        auto* root = new QSGNode;
        ghosts_.clear();
        clips_.clear();
        if (words_.isEmpty()) return root;
        if (swept()) {
            QColor dim = colors::OnBg;
            dim.setAlphaF(static_cast<float>(DIM));
            for (int i = 0; i < words_.size(); ++i) {
                Halves halves{makeClip(), makeClip()};
                halves.bright->appendChildNode(textNode(colors::OnBg, i));
                halves.dim->appendChildNode(textNode(dim, i));
                root->appendChildNode(halves.bright);
                root->appendChildNode(halves.dim);
                clips_.push_back(halves);
            }
        } else {
            const int copies = blur_ > 0.1 ? 1 + RING : 1;
            for (int i = 0; i < copies; ++i) {
                Ghost ghost{new QSGTransformNode, new QSGOpacityNode};
                ghost.fade->appendChildNode(textNode(colors::OnBg));
                ghost.move->appendChildNode(ghost.fade);
                root->appendChildNode(ghost.move);
                ghosts_.push_back(ghost);
            }
        }
        return root;
    }

    QStringList words_;
    std::vector<QRectF> boxes_;
    QFont font_;
    double lineHeight_ = 0;
    std::vector<float> fills_;
    double blur_ = 0;
    bool rebuild_ = true;
    // Owned by the scene graph; only touched in updatePaintNode, while the UI thread waits.
    std::vector<Ghost> ghosts_;
    std::vector<Halves> clips_;
};

LyricRow::LyricRow(Kind kind, const QString& text, std::function<void()> resized, QQuickItem* parent)
    : Pressable(parent), kind_(kind), resized_(std::move(resized)) {
    new HoverBackground(this, HOVER_RADIUS);
    text_ = new RowText(this);
    if (kind == Kind::Line) words_ = text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (kind == Kind::Break) words_ = {QStringLiteral("♪")};
    emphasis_ = new Tween(0, [this](double) {
        restyle();
        relayout();
    }, this);
    blur_ = new Tween(0, [this](double b) { text_->setBlur(b); }, this);
    restyle();
    relayout();
}

LyricRow::~LyricRow() = default;

double LyricRow::fontSize() const { return (SIZE + (ACTIVE_SIZE - SIZE) * emphasis_->value()) * scale_; }

void LyricRow::setLook(double width, double scale, bool centred) {
    if (width == width_ && scale == scale_ && centred == centred_) return;
    width_ = width;
    scale_ = scale;
    centred_ = centred;
    relayout();
}

void LyricRow::setFocus(bool active, double blur, bool dimmed, bool animate) {
    const bool bold = active != active_;
    active_ = active;
    dimmed_ = dimmed;
    if (animate) {
        emphasis_->to(active ? 1 : 0, motion::MOVE);
        blur_->to(blur, motion::MOVE);
    } else {
        emphasis_->jump(active ? 1 : 0);
        blur_->jump(blur);
    }
    if (!active && !fills_.empty()) setFills({});
    if (bold) relayout();
    restyle();
}

void LyricRow::setFills(std::vector<float> fills) {
    fills_ = std::move(fills);
    text_->setFills(fills_);
}

void LyricRow::setPulse(double alpha) {
    if (alpha == pulse_) return;
    pulse_ = alpha;
    restyle();
}

void LyricRow::setMask(double mask) { setOpacity(mask); }

std::vector<QRectF> LyricRow::wordBoxes() const {
    const double size = fontSize();
    QFontMetricsF metrics(lineFont(size, active_));
    std::vector<double> widths;
    for (const QString& word : words_) widths.push_back(metrics.horizontalAdvance(word));
    std::vector<QRectF> boxes = flow(widths, size * WORD_SPACE_EM, size * LINE_HEIGHT_EM,
                                     std::max(0.0, width_ - 2 * PAD_X), centred_);
    for (QRectF& box : boxes) box.translate(PAD_X, PAD_Y);
    return boxes;
}

// Re-flows the words at the current size; a new height is passed on so the list can move the rows below.
void LyricRow::relayout() {
    const double size = fontSize();
    const double lineHeight = size * LINE_HEIGHT_EM;
    const std::vector<QRectF> boxes = wordBoxes();
    double h = SPACER;
    if (kind_ != Kind::Spacer) {
        const double bottom = boxes.empty() ? lineHeight : boxes.back().bottom() - PAD_Y;
        h = std::max(bottom, lineHeight) + 2 * PAD_Y;
    }
    text_->setWords(words_, boxes, lineFont(size, active_), lineHeight);
    text_->setSize(QSizeF(width_, h));
    const bool changed = h != height() || width_ != width();
    setSize(QSizeF(width_, h));
    if (changed && resized_) resized_();
}

void LyricRow::restyle() {
    const double e = emphasis_->value();
    const double alpha = dimmed_ ? INACTIVE_ALPHA + (1 - INACTIVE_ALPHA) * e : 1;
    text_->setOpacity(alpha * pulse_);
}

}  // namespace apollo::ui::lyrics
