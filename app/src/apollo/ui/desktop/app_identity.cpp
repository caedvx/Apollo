// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/desktop/app_identity.hpp"

#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

namespace apollo::ui {

QIcon appIcon() {
    QSvgRenderer svg(QStringLiteral(":/icons/apollo.svg"));
    QIcon icon;
    if (!svg.isValid()) return icon;
    // One crisp bitmap per size rather than letting the icon scale a single one.
    for (int size : {16, 24, 32, 48, 64, 128, 256, 512}) {
        QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        svg.render(&painter);
        painter.end();
        icon.addPixmap(QPixmap::fromImage(image));
    }
    return icon;
}

void applyAppIdentity() {
    QGuiApplication::setDesktopFileName(DESKTOP_FILE);
    QGuiApplication::setWindowIcon(appIcon());
    QGuiApplication::setQuitOnLastWindowClosed(true);
}

}  // namespace apollo::ui
