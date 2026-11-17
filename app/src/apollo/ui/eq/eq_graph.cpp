// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/eq/eq_graph.hpp"

#include <QMouseEvent>
#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>
#include <algorithm>
#include <cmath>

#include "apollo/eq/biquad.hpp"
#include "apollo/ui/eq/eq_math.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

constexpr double RADIUS = 12;
constexpr double HANDLE = 16;
constexpr double HANDLE_BORDER = 2;
/// the old UI toolkit Stroke widths are in pixels, not dp: the other ear 1.5 px, the edited ear 2.5 px.
constexpr double OTHER_STROKE_PX = 1.5;
constexpr double CURVE_STROKE_PX = 2.5;

struct GridLine {
    double freq;
    const char* label;
};
constexpr GridLine FREQ_LINES[] = {{100.0, "100"}, {1000.0, "1k"}, {10000.0, "10k"}};
constexpr double GAIN_LINES[] = {-12.0, -6.0, 0.0, 6.0, 12.0};
constexpr double GAIN_LABELS[] = {12.0, -12.0};

/// Triangles with a colour per corner, as QSGVertexColorMaterial draws them (premultiplied alpha).
class TriangleList {
public:
    void triangle(QPointF a, QColor ca, QPointF b, QColor cb, QPointF c, QColor cc) {
        add(a, ca);
        add(b, cb);
        add(c, cc);
    }

    /// An axis-aligned rectangle in one colour.
    void rect(const QRectF& r, const QColor& color) {
        triangle(r.topLeft(), color, r.topRight(), color, r.bottomRight(), color);
        triangle(r.topLeft(), color, r.bottomRight(), color, r.bottomLeft(), color);
    }

    /// A band between two edges (a0-a1 and b0-b1), coloured per side, as two triangles.
    void band(QPointF a0, QPointF a1, QColor ca, QPointF b0, QPointF b1, QColor cb) {
        triangle(a0, ca, a1, ca, b1, cb);
        triangle(a0, ca, b1, cb, b0, cb);
    }

    /// A polyline `width` wide. The edges fade out over `fringe` (one device pixel) so the curve looks smooth
    /// without multisampling: per point, four offsets along the normal (transparent, solid, solid, transparent).
    void stroke(const std::vector<QPointF>& points, double width, double fringe, const QColor& color) {
        if (points.size() < 2) return;
        const double half = width / 2;
        // A line thinner than the fringe has no solid core; it gets fainter instead.
        const double core = std::max(0.0, half - fringe / 2);
        QColor solid = color;
        solid.setAlphaF(static_cast<float>(color.alphaF() * std::min(1.0, width / fringe)));
        const QColor clear = QColor::fromRgbF(color.redF(), color.greenF(), color.blueF(), 0);

        // The offset direction at each point: the average of the normals of the segments on either side,
        // lengthened so the band keeps its width round bends (a miter, capped at twice the width).
        std::vector<QPointF> offsets(points.size());
        auto normal = [](QPointF from, QPointF to) {
            const QPointF d = to - from;
            const double length = std::hypot(d.x(), d.y());
            return length > 0 ? QPointF(-d.y() / length, d.x() / length) : QPointF(0, 0);
        };
        for (std::size_t i = 0; i < points.size(); ++i) {
            const QPointF before = i > 0 ? normal(points[i - 1], points[i]) : normal(points[i], points[i + 1]);
            const QPointF after = i + 1 < points.size() ? normal(points[i], points[i + 1]) : before;
            QPointF sum = before + after;
            const double length = std::hypot(sum.x(), sum.y());
            if (length < 1e-9) {
                offsets[i] = before;
                continue;
            }
            sum /= length;
            const double cosine = QPointF::dotProduct(sum, before);
            offsets[i] = sum / std::max(cosine, 0.5);
        }
        for (std::size_t i = 0; i + 1 < points.size(); ++i) {
            const QPointF p = points[i], q = points[i + 1];
            const QPointF n = offsets[i], m = offsets[i + 1];
            const double outer = core + fringe;
            band(p - n * outer, q - m * outer, clear, p - n * core, q - m * core, solid);
            band(p - n * core, q - m * core, solid, p + n * core, q + m * core, solid);
            band(p + n * core, q + m * core, solid, p + n * outer, q + m * outer, clear);
        }
    }

    QSGGeometry* geometry() const {
        auto* geometry = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), static_cast<int>(vertices_.size()));
        geometry->setDrawingMode(QSGGeometry::DrawTriangles);
        std::ranges::copy(vertices_, geometry->vertexDataAsColoredPoint2D());
        return geometry;
    }

private:
    void add(QPointF p, const QColor& c) {
        const auto a = static_cast<float>(c.alphaF());
        auto byte = [a](float x) { return static_cast<uchar>(std::lround(x * a * 255)); };
        QSGGeometry::ColoredPoint2D v{};
        v.set(static_cast<float>(p.x()), static_cast<float>(p.y()), byte(c.redF()), byte(c.greenF()), byte(c.blueF()),
              static_cast<uchar>(std::lround(a * 255)));
        vertices_.push_back(v);
    }

    std::vector<QSGGeometry::ColoredPoint2D> vertices_;
};

}  // namespace

/// The grid and both curves, in one geometry node rebuilt whenever they change.
class EqGraph::Curves : public QQuickItem {
public:
    explicit Curves(EqGraph* graph) : QQuickItem(graph), graph_(graph) { setFlag(ItemHasContents); }

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override {
        if (width() <= 0 || height() <= 0) {
            delete old;
            return nullptr;
        }
        const double dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
        const double px = 1.0 / dpr;
        const double w = width(), h = height();
        // Grid lines are hairlines (one device pixel), snapped to the pixel grid so they stay crisp.
        auto snap = [dpr](double v) { return std::floor(v * dpr) / dpr; };
        TriangleList list;
        for (const GridLine& line : FREQ_LINES) {
            list.rect(QRectF(snap(eq_math::freqToX(line.freq, w)), 0, px, h), colors::Outline);
        }
        for (double gain : GAIN_LINES) {
            list.rect(QRectF(0, snap(eq_math::gainToY(gain, h)), w, px), gain == 0 ? colors::OutlineStrong : colors::Outline);
        }
        list.stroke(graph_->otherCurve_, OTHER_STROKE_PX * px, px, colors::Faint);
        list.stroke(graph_->curve_, CURVE_STROKE_PX * px, px, colors::OnBg);

        auto* node = static_cast<QSGGeometryNode*>(old);
        if (!node) {
            node = new QSGGeometryNode;
            node->setMaterial(new QSGVertexColorMaterial);
            node->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
        }
        node->setGeometry(list.geometry());
        node->markDirty(QSGNode::DirtyGeometry);
        return node;
    }

private:
    EqGraph* graph_;
};

/// A filter's handle: a 16 px dot with a black ring. Dragging moves it freely inside the graph and reports the
/// frequency and gain under it; the page writes them back, and the dot stays under the pointer until release.
class EqGraph::Handle : public QQuickItem {
public:
    Handle(EqGraph* graph, int index) : QQuickItem(graph), graph_(graph), index_(index) {
        dot_ = new RoundedRect(this);
        dot_->setSize(QSizeF(HANDLE, HANDLE));
        dot_->setRadius(HANDLE / 2);
        dot_->setBorder(colors::Bg, HANDLE_BORDER);
        setSize(QSizeF(HANDLE, HANDLE));
        setAcceptedMouseButtons(Qt::LeftButton);
    }

    void setFilter(const EqFilter& filter) {
        filter_ = filter;
        dot_->setColor(filter.enabled ? colors::OnBg : colors::OnBgMuted);
        if (!dragging_) placeAt(QPointF(eq_math::freqToX(filter.fc, graph_->width()), eq_math::gainToY(filter.gainDb, graph_->height())));
    }

    bool dragging() const { return dragging_; }

protected:
    void mousePressEvent(QMouseEvent* event) override {
        dragging_ = true;
        start_ = center();
        grab_ = event->scenePosition();
        event->accept();
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if (!dragging_) return;
        const double w = graph_->width(), h = graph_->height();
        const QPointF moved = start_ + (event->scenePosition() - grab_);
        const QPointF at(std::clamp(moved.x(), 0.0, w), std::clamp(moved.y(), 0.0, h));
        placeAt(at);
        emit graph_->filterDragged(index_, eq_math::dragged(filter_, at.x(), at.y(), w, h));
    }

    void mouseReleaseEvent(QMouseEvent*) override { finish(); }
    void mouseUngrabEvent() override { finish(); }

private:
    QPointF center() const { return position() + QPointF(HANDLE / 2, HANDLE / 2); }
    void placeAt(QPointF center) { setPosition(QPointF(std::round(center.x() - HANDLE / 2), std::round(center.y() - HANDLE / 2))); }

    void finish() {
        if (!dragging_) return;
        dragging_ = false;
        emit graph_->dragFinished();
        setFilter(filter_);
    }

    EqGraph* graph_;
    int index_;
    EqFilter filter_{};
    RoundedRect* dot_;
    bool dragging_ = false;
    QPointF start_;
    QPointF grab_;
};

EqGraph::EqGraph(QQuickItem* parent) : QQuickItem(parent), freqs_(biquad::logFreqs(POINTS)) {
    setClip(true);
    background_ = new RoundedRect(this);
    background_->setColor(colors::Glass);
    background_->setRadius(RADIUS);
    curves_ = new Curves(this);
    for (const GridLine& line : FREQ_LINES) labels_.push_back(new Text(line.label, type::num(), colors::Faint, this));
    for (double gain : GAIN_LABELS) {
        const QString label = (gain > 0 ? QStringLiteral("+") : QString()) + QString::number(static_cast<int>(gain)) + QStringLiteral(" dB");
        labels_.push_back(new Text(label, type::num(), colors::Faint, this));
    }
    // the old UI toolkit draws the border over the content, handles included.
    border_ = new RoundedRect(this);
    border_->setRadius(RADIUS);
    border_->setBorder(colors::Outline, 1);
    border_->setZ(1);
    setImplicitHeight(HEIGHT);
}

void EqGraph::setChannels(const EqChannel& shown, const std::optional<EqChannel>& other, int sampleRate) {
    channel_ = shown;
    EqChannel flat = shown;
    flat.preampDb = 0;
    response_ = biquad::responseDb(flat, sampleRate, freqs_);
    if (other) {
        EqChannel otherFlat = *other;
        otherFlat.preampDb = 0;
        otherResponse_ = biquad::responseDb(otherFlat, sampleRate, freqs_);
    } else {
        otherResponse_.clear();
    }
    syncHandles();
    layout();
}

QQuickItem* EqGraph::handle(int index) const {
    return index >= 0 && index < static_cast<int>(handles_.size()) ? handles_[static_cast<std::size_t>(index)] : nullptr;
}

void EqGraph::syncHandles() {
    // Handles follow the filter count; existing ones are kept so a drag in progress survives an update.
    while (handles_.size() > channel_.filters.size()) {
        delete handles_.back();
        handles_.pop_back();
    }
    while (handles_.size() < channel_.filters.size()) handles_.push_back(new Handle(this, static_cast<int>(handles_.size())));
}

void EqGraph::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.size() != previous.size()) layout();
}

void EqGraph::layout() {
    const double w = width(), h = height();
    background_->setSize(size());
    border_->setSize(size());
    curves_->setSize(size());
    curve_ = w > 0 ? eq_math::curvePoints(freqs_, response_, w, h) : std::vector<QPointF>{};
    otherCurve_ = w > 0 ? eq_math::curvePoints(freqs_, otherResponse_, w, h) : std::vector<QPointF>{};
    curves_->update();

    std::size_t i = 0;
    for (const GridLine& line : FREQ_LINES) {
        labels_[i++]->setPosition(QPointF(std::round(eq_math::freqToX(line.freq, w)) + 6, std::round(h - 22)));
    }
    for (double gain : GAIN_LABELS) labels_[i++]->setPosition(QPointF(8, std::round(eq_math::gainToY(gain, h)) - 18));
    for (std::size_t f = 0; f < handles_.size(); ++f) handles_[f]->setFilter(channel_.filters[f]);
}

}  // namespace apollo::ui
