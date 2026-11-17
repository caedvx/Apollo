// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/player/bar_art.hpp"

#include <QConicalGradient>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/player/playback_clock.hpp"
#include "apollo/ui/scene/image.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui::player {

namespace {

// A real jewel case in millimetres (JewelCase3d).
constexpr double CASE_W = 142;
constexpr double CASE_H = 125;
constexpr double CASE_D = 10.4;
constexpr double HINGE_W = 8;
constexpr double BOOKLET = 120;
constexpr double BOOKLET_X = 15;
constexpr double FOCAL = 3.1;  // camera focal length in case widths
constexpr int SPIN_EASE_MS = 900;

QColor rgba(int rgb, double alpha) {
    QColor c{static_cast<QRgb>(rgb)};
    c.setAlphaF(static_cast<float>(alpha));
    return c;
}

QColor white(double alpha) { return colors::white(alpha); }
QColor black(double alpha) { return QColor::fromRgbF(0, 0, 0, static_cast<float>(alpha)); }

QImage canvas(QSizeF size, double dpr) {
    QImage image(std::max(1, static_cast<int>(std::ceil(size.width() * dpr))),
                 std::max(1, static_cast<int>(std::ceil(size.height() * dpr))), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    image.setDevicePixelRatio(dpr);
    return image;
}

/// the old UI toolkit's sweepGradient: evenly spaced colours clockwise from 3 o'clock. Qt's conical gradient runs
/// counter-clockwise, so each stop goes at 1 - t.
QConicalGradient sweep(QPointF centre, std::initializer_list<QColor> stops) {
    QConicalGradient g(centre, 0);
    const auto n = static_cast<double>(stops.size() - 1);
    int i = 0;
    for (const QColor& c : stops) g.setColorAt(1 - i++ / n, c);
    return g;
}

void ring(QPainter& p, QPointF c, double radius, const QColor& color, double width) {
    p.setPen(QPen(color, width));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(c, radius, radius);
    p.setPen(Qt::NoPen);
}

void disc(QPainter& p, QPointF c, double radius, const QBrush& brush) {
    p.setPen(Qt::NoPen);
    p.setBrush(brush);
    p.drawEllipse(c, radius, radius);
}

/// The spindle hole goes through every layer.
void punchHole(QPainter& p, QPointF c, double r) {
    p.setCompositionMode(QPainter::CompositionMode_Clear);
    disc(p, c, r * 0.1, Qt::black);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
}

}  // namespace

QImage paintCaseFront(QSizeF box, double dpr, const QImage& cover) {
    QImage image = canvas(box, dpr);
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    // Fit the case to the box, then the camera's perspective: the front face sits CASE_D/2 nearer than the centre.
    const double fit = std::min(box.height() / CASE_H, box.width() / CASE_W);
    const double focal = CASE_W * FOCAL;
    const double u = fit * focal / (focal - CASE_D / 2);
    const double w = CASE_W * u;
    const double h = CASE_H * u;
    p.translate((box.width() - w) / 2, (box.height() - h) / 2);

    p.fillRect(QRectF(0, 0, w, h), QColor(0x06, 0x06, 0x06));
    const double bx = BOOKLET_X * u;
    const double by = (CASE_H - BOOKLET) / 2 * u;
    const double b = BOOKLET * u;
    const QRectF booklet(bx, by, b, b);
    p.fillRect(booklet, QColor(0x1C, 0x1C, 0x1C));
    if (!cover.isNull()) p.drawImage(booklet, cover);
    // Booklet sits a hair under the lid: a soft inner shadow along its top.
    QLinearGradient shadow(0, by, 0, by + 3 * u);
    shadow.setColorAt(0, black(0.35));
    shadow.setColorAt(1, Qt::transparent);
    p.fillRect(QRectF(bx, by, b, 3 * u), shadow);
    // Lid tabs on the opening side that hold the booklet.
    for (double t : {0.16, 0.84}) p.fillRect(QRectF(bx + b - 1.6 * u, by + b * t - 4 * u, 2.4 * u, 8 * u), white(0.05));
    // Hinge: frosted plastic with fine ribs and the knuckle seam.
    p.fillRect(QRectF(0, 0, HINGE_W * u, h), rgba(0x8A8A8A, 0.16));
    p.setPen(QPen(white(0.07), 0.5 * u));
    for (double x = 0.8 * u; x < HINGE_W * u - 0.6 * u; x += 0.9 * u) p.drawLine(QPointF(x, 0), QPointF(x, h));
    p.setPen(QPen(white(0.28), 0.5 * u));
    p.drawLine(QPointF(HINGE_W * u, 0), QPointF(HINGE_W * u, h));
    p.setPen(Qt::NoPen);
    for (double t : {0.06, 0.94}) p.fillRect(QRectF(0, h * t - 4 * u, HINGE_W * u, 8 * u), white(0.16));
    // Raised lid lip inside the edge.
    p.setPen(QPen(white(0.10), 0.6 * u));
    p.drawRect(QRectF(1.4 * u, 1.4 * u, w - 2.8 * u, h - 2.8 * u));
    p.setPen(Qt::NoPen);
    // Glare across the lid, as at yaw 0 (g = 0.36).
    const double g = 0.36;
    QLinearGradient glare(0, 0, w, h);
    for (auto [t, c] : {std::pair{g - 0.22, QColor(Qt::transparent)}, {g - 0.04, white(0.13)}, {g, white(0.2)},
                        {g + 0.03, white(0.06)}, {g + 0.2, QColor(Qt::transparent)}})
        glare.setColorAt(std::clamp(t, 0.0, 1.0), c);
    p.fillRect(QRectF(0, 0, w, h), glare);
    p.fillRect(QRectF(0, 0, w, h), white(0.025));
    p.setPen(QPen(white(0.3), 0.45 * u));
    p.drawRect(QRectF(0, 0, w, h));
    return image;
}

QImage paintDiscBase(double size, double dpr) {
    QImage image = canvas(QSizeF(size, size), dpr);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    const double r = size / 2;
    const QPointF c(r, r);
    disc(p, c, r, sweep(c, {QColor(0xE9E9E9), QColor(0x9C9C9C), QColor(0xF7F7F7), QColor(0x8C8C8C), QColor(0xE9E9E9)}));
    punchHole(p, c, r);
    return image;
}

QImage paintDiscBand(double size, double dpr, const QImage& cover) {
    QImage image = canvas(QSizeF(size, size), dpr);
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const double r = size / 2;
    const QPointF c(r, r);
    QPainterPath band;
    band.addEllipse(c, r * 0.97, r * 0.97);
    band.addEllipse(c, r * 0.38, r * 0.38);
    band.setFillRule(Qt::OddEvenFill);
    p.setClipPath(band);
    p.fillRect(QRectF(0, 0, size, size), colors::Surface3);
    if (!cover.isNull()) p.drawImage(QRectF(0, 0, size, size), cover);
    return image;
}

QImage paintDiscOverlay(double size, double dpr) {
    QImage image = canvas(QSizeF(size, size), dpr);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    const double r = size / 2;
    const QPointF c(r, r);
    // Clear plastic ring around the hub, and the stacking ring moulded into it.
    disc(p, c, r * 0.38, white(0.14));
    ring(p, c, r * 0.3, black(0.25), r * 0.012);
    ring(p, c, r * 0.24, white(0.45), r * 0.01);
    // The light stays put while the disc turns under it.
    disc(p, c, r,
         sweep(c, {Qt::transparent, white(0.16), Qt::transparent, black(0.10), Qt::transparent, white(0.12),
                   Qt::transparent}));
    QLinearGradient sheen(0, 0, size, size);
    sheen.setColorAt(0, white(0.22));
    sheen.setColorAt(0.45, Qt::transparent);
    sheen.setColorAt(1, black(0.18));
    disc(p, c, r, sheen);
    ring(p, c, r - 0.75, white(0.35), 1.5);
    punchHole(p, c, r);
    return image;
}

namespace {
constexpr double DISC = 46;
const QPointF DISC_AT(30, 4);
const QSizeF CASE_BOX(58, 54);
}  // namespace

BarArt::BarArt(QQuickItem* parent) : QQuickItem(parent) {
    setSize(QSizeF(WIDTH, HEIGHT));
    // Drawn back to front: the disc under the case.
    auto place = [this](QPointF at, QSizeF size) {
        auto* image = new Image(this);
        image->setPosition(at);
        image->setSize(size);
        return image;
    };
    discBase_ = place(DISC_AT, QSizeF(DISC, DISC));
    discBand_ = place(DISC_AT, QSizeF(DISC, DISC));
    discOverlay_ = place(DISC_AT, QSizeF(DISC, DISC));
    case_ = place(QPointF(0, 0), CASE_BOX);
    discBand_->setTransformOrigin(QQuickItem::Center);

    ticker_ = new FrameTicker([this](std::int64_t dt) { frame(dt); }, this);
    speed_ = new Tween(0, [this](double v) { if (!playing_ && v == 0) ticker_->stop(); }, this);
    fade_ = new Tween(1, [this](double v) { setOpacity(v); }, this);
    connect(this, &QQuickItem::windowChanged, this, [this](QQuickWindow*) { repaint(); });
    repaint();
}

void BarArt::setCover(const QImage& cover) {
    cover_ = cover;
    repaint();
}

void BarArt::setPlaying(bool playing) {
    if (playing == playing_) return;
    playing_ = playing;
    if (playing) ticker_->run();
    speed_->to(playing ? 1 : 0, SPIN_EASE_MS);
}

void BarArt::setShown(bool shown, bool animate) {
    if (animate) fade_->to(shown ? 1 : 0, motion::QUICK);
    else fade_->jump(shown ? 1 : 0);
}

void BarArt::repaint() {
    // Painted at least at 2× so the art stays crisp on scaled screens and while the band turns.
    const double dpr = std::max(2.0, window() ? window()->effectiveDevicePixelRatio() : 1.0);
    discBase_->setImage(paintDiscBase(DISC, dpr));
    discBand_->setImage(paintDiscBand(DISC, dpr, cover_));
    discOverlay_->setImage(paintDiscOverlay(DISC, dpr));
    case_->setImage(paintCaseFront(CASE_BOX, dpr, cover_));
}

void BarArt::frame(std::int64_t dtMs) {
    turned_ += speed_->value() * static_cast<double>(dtMs) / 1000.0 * 360.0 / SECONDS_PER_TURN;
    // Wrap on whole turns so the angle never loses precision in long sessions.
    turned_ = std::fmod(turned_, 36000.0);
    discBand_->setRotation(turned_);
}

}  // namespace apollo::ui::player
