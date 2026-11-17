// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/cd/disc.hpp"

#include <QAbstractAnimation>
#include <QFontMetricsF>
#include <QMatrix4x4>
#include <QQuickWindow>
#include <QSGTextNode>
#include <QSGTransformNode>
#include <QTextLayout>
#include <algorithm>
#include <cmath>
#include <numbers>

#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/cd/case_material.hpp"
#include "apollo/ui/cd/cover_source.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui::cd {

// --- DiscSpin ---

/// Qt's animation clock (vsync), forwarding the time between frames. A rotation that never ends has no target to
/// tween or spring to, so the spin keeps its own clock; only its speed eases, through a Tween.
class DiscSpin::Clock : public QAbstractAnimation {
public:
    explicit Clock(DiscSpin* spin) : QAbstractAnimation(spin), spin_(spin) {}
    int duration() const override { return -1; }
    void begin() {
        if (state() == Running) return;
        last_ = 0;
        start();
    }

protected:
    void updateCurrentTime(int ms) override {
        const int dt = ms - last_;
        last_ = ms;
        spin_->advance(dt / 1000.0);
    }

private:
    DiscSpin* spin_;
    int last_ = 0;
};

DiscSpin::DiscSpin(QObject* parent, bool playing) : QObject(parent), clock_(new Clock(this)), playing_(playing) {
    speed_ = new Tween(playing ? 1 : 0, [](double) {}, this);
    if (playing) clock_->begin();
}

DiscSpin::~DiscSpin() = default;

double DiscSpin::speed() const { return speed_->value(); }

void DiscSpin::setPlaying(bool playing) {
    if (playing == playing_) return;
    playing_ = playing;
    speed_->to(playing ? 1 : 0, EASE_MS);
    if (playing) clock_->begin();
}

void DiscSpin::advance(double seconds) {
    turns_ += speed() * seconds * 360.0 / SECONDS_PER_TURN;
    // Wrap on a whole number of turns so the number never loses precision on long sessions.
    turns_ = std::fmod(turns_, 36'000.0);
    angle_ = turns_;
    emit turned(angle_);
    if (!playing_ && speed() <= 0) clock_->stop();
}

// --- Disc ---

namespace {

/// The disc's nodes: silver and label, the print, then hub and sheen. Owns the cover's texture.
class DiscNode : public QSGTransformNode {
public:
    explicit DiscNode(QQuickWindow* window) {
        base = new PaintNode(Paint::DiscBase);
        appendChildNode(base);
        printAt = new QSGTransformNode;
        print = window->createTextNode();
        print->setRenderType(QSGTextNode::QtRendering);
        printAt->appendChildNode(print);
        appendChildNode(printAt);
        over = new PaintNode(Paint::DiscOver);
        appendChildNode(over);
    }

    CoverTexture cover;
    PaintNode* base;
    QSGTransformNode* printAt;
    QSGTextNode* print;
    PaintNode* over;
    QString printed;
    double printedRadius = 0;
    QSizeF printSize;
};

}  // namespace

Disc::Disc(UiContext& ui, QQuickItem* parent) : QQuickItem(parent), covers_(new CoverSource(ui.covers, this)) {
    setFlag(ItemHasContents);
    connect(covers_, &CoverSource::ready, this, &Disc::refreshCover);
    own_ = new DiscSpin(this);
    follow(own_);
}

void Disc::setCover(const QString& coverArt) {
    if (coverArt == coverArt_) return;
    coverArt_ = coverArt;
    refreshCover();
}

void Disc::refreshCover() {
    image_ = covers_->get(coverArt_);
    update();
}

void Disc::setPrint(const QString& print) {
    print_ = print.toUpper();
    update();
}

void Disc::setPlaying(bool playing) {
    if (own_) own_->setPlaying(playing);
}

void Disc::setSpins(bool spins) {
    spins_ = spins;
    if (!spins) {
        follow(nullptr);
        delete own_;
        own_ = nullptr;
    } else if (!own_) {
        own_ = new DiscSpin(this);
        follow(own_);
    }
}

void Disc::setSpin(DiscSpin* shared) { follow(shared ? shared : own_); }

void Disc::follow(DiscSpin* spin) {
    disconnect(turning_);
    spin_ = spin;
    if (spin) turning_ = connect(spin, &DiscSpin::turned, this, [this] { update(); });
    update();
}

bool Disc::spinning() const { return spins_ && spin_ && spin_->playing(); }

double Disc::angle() const { return spin_ ? spin_->angle() : 0; }

QSGNode* Disc::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    const double side = std::min(width(), height());
    if (side <= 0) {
        delete old;
        return nullptr;
    }
    auto* node = static_cast<DiscNode*>(old);
    if (!node) node = new DiscNode(window());
    const double r = side / 2;
    QMatrix4x4 at;
    at.translate(static_cast<float>((width() - side) / 2), static_cast<float>((height() - side) / 2));
    node->setMatrix(at);
    node->cover.update(window(), image_);
    const float turn = static_cast<float>(angle() * std::numbers::pi / 180);
    for (PaintNode* part : {node->base, node->over}) {
        part->setArea(QSizeF(side, side), 1);
        node->cover.apply(*part);
        part->values().params[0] = turn;
        part->markDirty(QSGNode::DirtyMaterial);
    }

    // The print: bold, 6.5 % of the radius (at least 5 px), spaced 0.14 em, only on discs big enough to read.
    const QString label = r < 40 ? QString() : print_;
    if (label != node->printed || r != node->printedRadius) {
        node->printed = label;
        node->printedRadius = r;
        node->print->clear();
        node->printSize = {};
        if (!label.isEmpty()) {
            QFont font = type::detail();
            const double px = std::max(r * 0.065, 5.0);
            font.setPointSizeF(px * 0.75);
            font.setWeight(QFont::Bold);
            font.setLetterSpacing(QFont::AbsoluteSpacing, 0.14 * px);
            QTextLayout layout(QFontMetricsF(font).elidedText(label, Qt::ElideRight, r * 1.1), font);
            layout.beginLayout();
            QTextLine line = layout.createLine();
            line.setLineWidth(1e6);
            layout.endLayout();
            node->print->setColor(colors::white(0.85));
            node->print->addTextLayout(QPointF(0, 0), &layout);
            node->printSize = QSizeF(line.naturalTextWidth(), line.height());
        }
    }
    if (!node->printSize.isEmpty()) {
        // Turned with the disc about its centre, set just under the hub.
        QMatrix4x4 m;
        m.translate(static_cast<float>(r), static_cast<float>(r));
        m.rotate(static_cast<float>(angle()), 0, 0, 1);
        m.translate(static_cast<float>(-r), static_cast<float>(-r));
        m.translate(static_cast<float>(r - node->printSize.width() / 2), static_cast<float>(r + r * 0.56));
        node->printAt->setMatrix(m);
    }
    return node;
}

}  // namespace apollo::ui::cd
