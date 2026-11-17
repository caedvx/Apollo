// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QImage>
#include <QObject>
#include <QString>

namespace apollo::ui {

/// Cover art for the UI. get() never blocks: it returns the image when it is already in memory, otherwise a null
/// image, starts loading (network, disk, decode all off the UI thread) and emits loaded() once it is ready.
/// Lives on the UI thread.
class CoverLoader : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    /// `sizePx` is the largest side wanted, in device pixels; implementations may return a bigger image.
    virtual QImage get(const QString& coverArt, int sizePx) = 0;

signals:
    void loaded(const QString& coverArt);
};

}  // namespace apollo::ui
