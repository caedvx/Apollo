// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>

namespace apollo::ui {

/// Which art glows behind the whole app: a page's own album while it is shown, else the playing one. Pages claim it
/// while on screen and release it when they go (Backdrop BackdropArt / BackdropFrom). The shell feeds
/// `art(playing)` to its AmbientCover and follows changed().
class BackdropArt : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    /// `by` identifies the claimant (usually the page item); the latest claim wins.
    void claim(const void* by, const QString& coverArt);
    /// Only the latest claimant can clear it; a page leaving after its replacement arrived changes nothing.
    void release(const void* by);

    /// The claimed art, or empty when no page claims it (or the claimant has none).
    const QString& override() const { return override_; }
    /// What to show: the claimed art if there is one, else `playing`.
    QString art(const QString& playing) const { return override_.isEmpty() ? playing : override_; }

signals:
    void changed();

private:
    const void* owner_ = nullptr;
    QString override_;
};

}  // namespace apollo::ui
