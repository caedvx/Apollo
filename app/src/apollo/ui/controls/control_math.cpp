// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/controls/control_math.hpp"

#include <QLocale>
#include <algorithm>
#include <cmath>

namespace apollo::ui::controls {

double sliderValueAt(double x, double width) {
    if (!(width > 0)) return 0;
    return std::clamp(x / width, 0.0, 1.0);
}

QString formatNumber(double value) {
    double rounded = std::round(value * 100) / 100;
    if (rounded == 0) rounded = 0;  // no "-0"
    QString text = QString::number(rounded, 'f', 2);
    while (text.endsWith(u'0')) text.chop(1);
    if (text.endsWith(u'.')) text.chop(1);
    return text;
}

std::optional<double> parseNumber(const QString& text) {
    QString normal = text;
    normal.replace(u',', u'.');
    bool ok = false;
    // The C locale: '.' is the decimal point and there are no group separators, whatever the system language.
    const double value = QLocale::c().toDouble(normal.trimmed(), &ok);
    if (!ok || !std::isfinite(value)) return std::nullopt;
    return value;
}

}  // namespace apollo::ui::controls
