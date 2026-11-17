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

    /// Covers asked for at least this big may come from better art than the server's (Cover: size >= 500).
    static constexpr int HI_RES_FROM_PX = 500;

    /// `sizePx` is the largest side wanted, in device pixels; implementations may return a bigger image.
    virtual QImage get(const QString& coverArt, int sizePx) = 0;

    /// Says which album a cover belongs to, so a loader that can may look for better art for it. Call it only for
    /// covers shown large (HI_RES_FROM_PX and up), as the lookup goes out to the internet. Does nothing by default.
    virtual void describe(const QString& /*coverArt*/, const QString& /*album*/, const QString& /*artist*/) {}

signals:
    void loaded(const QString& coverArt);
};

}  // namespace apollo::ui
