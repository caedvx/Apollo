// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/theme/theme.hpp"

#include <QFontDatabase>
#include <QPointF>
#include <QtGlobal>
#include <cmath>

namespace apollo::ui {

QEasingCurve motion::expoOut() {
    QEasingCurve curve(QEasingCurve::BezierSpline);
    curve.addCubicBezierSegment(QPointF(0.22, 1.0), QPointF(0.36, 1.0), QPointF(1.0, 1.0));
    return curve;
}

int motion::ms(int duration) {
    static const double slow = [] {
        bool ok = false;
        double factor = qEnvironmentVariable("APOLLO_SLOWMO").toDouble(&ok);
        return ok && factor > 0 ? factor : 1.0;
    }();
    return static_cast<int>(std::lround(duration * slow));
}

void type::loadFonts() {
    for (const char* file : {"geist_regular", "geist_medium", "geist_semi_bold", "geist_bold", "geist_mono_regular",
                             "geist_mono_medium"}) {
        QFontDatabase::addApplicationFont(QStringLiteral(":/fonts/%1.ttf").arg(QLatin1StringView(file)));
    }
}

namespace {

QFont font(const char* family, double size, QFont::Weight weight, double letterSpacingEm = 0) {
    QFont f(QString::fromLatin1(family));
    // the old UI toolkit sp equal logical pixels; Qt sizes text in points, 0.75 pt per pixel at the 96 dpi Qt Quick assumes.
    f.setPointSizeF(size * 0.75);
    f.setWeight(weight);
    if (letterSpacingEm != 0) f.setLetterSpacing(QFont::AbsoluteSpacing, letterSpacingEm * size);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

}  // namespace

QFont type::display() { return font("Geist", 24, QFont::Bold, -0.025); }
QFont type::title() { return font("Geist", 18, QFont::DemiBold); }
QFont type::section() { return font("Geist", 14, QFont::DemiBold); }
QFont type::body() { return font("Geist", 13, QFont::Medium); }
QFont type::detail() { return font("Geist", 11, QFont::Normal); }
QFont type::label() { return font("Geist Mono", 10.5, QFont::Medium, 0.02); }
QFont type::num() { return font("Geist Mono", 11, QFont::Medium); }

}  // namespace apollo::ui
