// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QImage>
#include <QObject>
#include <QSet>
#include <QString>

namespace apollo::ui {

class CoverLoader;

namespace cd {

/// Covers for the CD items, at the 600 px the cases and discs are printed from. get() never blocks: a cover not in
/// memory yet comes back null, and `ready` fires once it has loaded so the item can ask again.
class CoverSource : public QObject {
    Q_OBJECT

public:
    static constexpr int SIZE = 600;

    CoverSource(CoverLoader& loader, QObject* parent);

    QImage get(const QString& coverArt);

signals:
    void ready();

private:
    CoverLoader& loader_;
    QSet<QString> waiting_;
};

}  // namespace cd
}  // namespace apollo::ui
