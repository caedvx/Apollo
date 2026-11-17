// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/eq/eq_math.hpp"

#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace apollo::ui::eq_math {

double freqToX(double freq, double w) { return w * std::log10(freq / 20.0) / 3.0; }

double xToFreq(double x, double w) { return std::clamp(20.0 * std::pow(10.0, 3.0 * x / w), 20.0, 20'000.0); }

double gainToY(double gainDb, double h) { return h / 2 - gainDb / GAIN_RANGE * h / 2; }

double yToGain(double y, double h) { return std::clamp((h / 2 - y) / (h / 2) * GAIN_RANGE, -GAIN_RANGE, GAIN_RANGE); }

std::vector<QPointF> curvePoints(std::span<const double> freqs, std::span<const double> db, double w, double h) {
    std::vector<QPointF> points;
    const std::size_t count = std::min(freqs.size(), db.size());
    points.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const double gain = std::clamp(db[i], -GAIN_RANGE * 2, GAIN_RANGE * 2);
        points.emplace_back(freqToX(freqs[i], w), gainToY(gain, h));
    }
    return points;
}

QString outputLabel(const std::optional<std::string>& outputId) {
    if (!outputId) return QStringLiteral("unknown");
    QString name = QString::fromStdString(*outputId);
    // the old app's substringAfter/substringBefore keep the whole string when the delimiter is missing.
    if (qsizetype colon = name.indexOf(u':'); colon >= 0) name = name.mid(colon + 1);
    if (name.startsWith(QStringLiteral("alsa_output."))) name = name.mid(12);
    if (qsizetype cut = name.indexOf(QStringLiteral("-00")); cut >= 0) name = name.left(cut);
    return name;
}

QString oneDecimal(double value) {
    // Math.round: halves go up, toward +infinity (-7.15 -> -7.1).
    const double tenths = std::floor(value * 10 + 0.5);
    return QString::number(tenths / 10.0, 'f', 1);
}

QString importName(const QString& typed, const QString& body) {
    QString name = typed.trimmed();
    if (!name.isEmpty()) return name;
    static const QRegularExpression lineBreak(QStringLiteral("\r\n|\n|\r"));
    return body.section(lineBreak, 0, 0).left(40);
}

EqFilter nextType(const EqFilter& filter) {
    EqFilter next = filter;
    switch (filter.type) {
        case FilterType::Peak: next.type = FilterType::LowShelf; break;
        case FilterType::LowShelf: next.type = FilterType::HighShelf; break;
        case FilterType::HighShelf: next.type = FilterType::Peak; break;
    }
    if (next.type != FilterType::Peak) next.q = std::min(next.q, EqProfile::MAX_SHELF_Q);
    return next;
}

EqFilter withFc(EqFilter filter, double fc) {
    filter.fc = std::clamp(fc, EqProfile::MIN_FC_HZ, 22'000.0);
    return filter;
}

EqFilter withGain(EqFilter filter, double gainDb) {
    filter.gainDb = std::clamp(gainDb, -EqProfile::MAX_GAIN_DB, EqProfile::MAX_GAIN_DB);
    return filter;
}

EqFilter withQ(EqFilter filter, double q) {
    filter.q = std::clamp(q, 0.01, 30.0);
    return filter;
}

EqFilter dragged(EqFilter filter, double x, double y, double w, double h) {
    filter.fc = std::floor(xToFreq(x, w) + 0.5);
    filter.gainDb = std::floor(yToGain(y, h) * 10 + 0.5) / 10.0;
    return filter;
}

EqFilter newFilter() { return EqFilter{.type = FilterType::Peak, .fc = 1000.0, .gainDb = 0.0, .q = 1.0}; }

}  // namespace apollo::ui::eq_math
