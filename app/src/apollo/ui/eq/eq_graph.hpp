// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointF>
#include <QQuickItem>
#include <optional>
#include <vector>

#include "apollo/eq/eq_profile.hpp"

namespace apollo::ui {

class RoundedRect;
class Text;

/// The response graph (EqScreen EqGraph): a glass box with a log-frequency grid, the edited ear's curve in white
/// over the other ear's in faint white, and a round handle per filter that drags its frequency and gain.
/// the old app draws it 280 px tall; the page sets the size.
class EqGraph : public QQuickItem {
    Q_OBJECT

public:
    static constexpr double HEIGHT = 280;
    /// the old app computes the curve at 400 log-spaced frequencies.
    static constexpr int POINTS = 400;

    explicit EqGraph(QQuickItem* parent = nullptr);

    /// `shown` is the ear being edited, `other` the second ear of a per-ear profile. Preamps are left out of the
    /// curves, so they show the filters' shape.
    void setChannels(const EqChannel& shown, const std::optional<EqChannel>& other, int sampleRate);

    /// The curves in item coordinates (tests).
    const std::vector<QPointF>& curve() const { return curve_; }
    const std::vector<QPointF>& otherCurve() const { return otherCurve_; }
    /// The handle for filter `index`, or null.
    QQuickItem* handle(int index) const;

signals:
    /// A handle is being dragged: filter `index` now has this frequency and gain.
    void filterDragged(int index, const EqFilter& filter);
    void dragFinished();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    class Handle;
    class Curves;
    void layout();
    void syncHandles();

    std::vector<double> freqs_;
    EqChannel channel_{};
    std::vector<double> response_;
    std::vector<double> otherResponse_;
    std::vector<QPointF> curve_;
    std::vector<QPointF> otherCurve_;
    RoundedRect* background_;
    Curves* curves_;
    std::vector<Text*> labels_;
    std::vector<Handle*> handles_;
    RoundedRect* border_;
};

}  // namespace apollo::ui
