// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/ambient/blur.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace apollo::ui::blur {

namespace {

std::vector<float> kernel(double sigma) {
    const int radius = static_cast<int>(std::ceil(3 * sigma));
    std::vector<float> weights(static_cast<size_t>(2 * radius + 1));
    float sum = 0;
    for (int i = -radius; i <= radius; ++i) {
        const auto w = static_cast<float>(std::exp(-(i * i) / (2 * sigma * sigma)));
        weights[static_cast<size_t>(i + radius)] = w;
        sum += w;
    }
    for (float& w : weights) w /= sum;
    return weights;
}

/// One pass along rows (`horizontal`) or columns; reads `from`, writes `to`, indices past the edge clamp to it.
void pass(const QImage& from, QImage& to, const std::vector<float>& weights, bool horizontal) {
    const int radius = static_cast<int>(weights.size() / 2);
    const int w = from.width();
    const int h = from.height();
    const int lines = horizontal ? h : w;
    const int length = horizontal ? w : h;
    for (int line = 0; line < lines; ++line) {
        for (int at = 0; at < length; ++at) {
            std::array<float, 4> acc{};
            for (int k = -radius; k <= radius; ++k) {
                const int i = std::clamp(at + k, 0, length - 1);
                const QRgb p = horizontal ? reinterpret_cast<const QRgb*>(from.constScanLine(line))[i]
                                          : reinterpret_cast<const QRgb*>(from.constScanLine(i))[line];
                const float wk = weights[static_cast<size_t>(k + radius)];
                acc[0] += wk * static_cast<float>(qAlpha(p));
                acc[1] += wk * static_cast<float>(qRed(p));
                acc[2] += wk * static_cast<float>(qGreen(p));
                acc[3] += wk * static_cast<float>(qBlue(p));
            }
            auto byte = [](float v) { return static_cast<int>(std::lround(std::clamp(v, 0.0f, 255.0f))); };
            const QRgb out = qRgba(byte(acc[1]), byte(acc[2]), byte(acc[3]), byte(acc[0]));
            if (horizontal) reinterpret_cast<QRgb*>(to.scanLine(line))[at] = out;
            else reinterpret_cast<QRgb*>(to.scanLine(at))[line] = out;
        }
    }
}

}  // namespace

double sigmaForRadius(double radiusPx) { return radiusPx > 0 ? 0.57735 * radiusPx + 0.5 : 0; }

double sourceSigma(QSizeF area, QSize source, double radiusDp, double devicePixelRatio) {
    if (area.isEmpty() || source.isEmpty() || devicePixelRatio <= 0) return 0;
    const double sigmaLogical = sigmaForRadius(radiusDp * devicePixelRatio) / devicePixelRatio;
    const double crop = std::max(area.width() / source.width(), area.height() / source.height());
    return sigmaLogical / crop;
}

QImage gaussian(const QImage& source, double sigma) {
    if (source.isNull()) return {};
    QImage work = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (sigma < MIN_SIGMA) return work;
    if (sigma > WORK_SIGMA) {
        const double shrink = WORK_SIGMA / sigma;
        const int w = std::max(1, static_cast<int>(std::lround(work.width() * shrink)));
        const int h = std::max(1, static_cast<int>(std::lround(work.height() * shrink)));
        work = work.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        sigma *= static_cast<double>(w) / source.width();
    }
    // Premultiplied channels blur correctly: transparent pixels add no colour.
    const std::vector<float> weights = kernel(sigma);
    QImage across(work.size(), QImage::Format_ARGB32_Premultiplied);
    pass(work, across, weights, true);
    pass(across, work, weights, false);
    return work;
}

}  // namespace apollo::ui::blur
