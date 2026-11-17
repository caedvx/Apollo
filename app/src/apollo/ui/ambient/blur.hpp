// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QImage>
#include <QSize>
#include <QSizeF>

namespace apollo::ui::blur {

/// Sigma below which a blur is skipped.
inline constexpr double MIN_SIGMA = 0.5;
/// The blur runs on a copy shrunk until sigma is about this many texels: the result is the same once drawn
/// magnified with linear filtering, at a fraction of the work.
inline constexpr double WORK_SIGMA = 3;

/// The Gaussian sigma (px) that the old UI toolkit Desktop's Modifier.blur(radius) uses: Skia's 0.57735 * radius + 0.5.
double sigmaForRadius(double radiusPx);

/// Sigma in source pixels for the old UI toolkit's blur(radiusDp) over an image of `source` size cropped to fill `area`
/// (logical px): the blur runs in the item's own pixels, after the crop has scaled the image up.
double sourceSigma(QSizeF area, QSize source, double radiusDp, double devicePixelRatio);

/// A Gaussian blur of `source` with `sigma` in source pixels, edges clamped (the old UI toolkit's default edge treatment).
/// Returns a premultiplied image, possibly smaller than `source` (see WORK_SIGMA); draw it at the source's size.
/// Pure: safe on any thread.
QImage gaussian(const QImage& source, double sigma);

}  // namespace apollo::ui::blur
