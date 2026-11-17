// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/align_record.hpp"

#include <array>
#include <utility>

#include <QChar>
#include <QCryptographicHash>
#include <QList>
#include <QString>

namespace apollo::aligner {

namespace {

constexpr std::array<std::pair<AlignStatus, std::string_view>, 4> NAMES{{
    {AlignStatus::Ready, "READY"},
    {AlignStatus::Rejected, "REJECTED"},
    {AlignStatus::NoLyrics, "NO_LYRICS"},
    {AlignStatus::UnsupportedLanguage, "UNSUPPORTED_LANGUAGE"},
}};

// Lowercase, then keep only Unicode letters and digits (the the old app code's `[^\p{L}\p{N}]+` removal).
std::string normalise(const std::optional<std::string>& text) {
    const QString lower = QString::fromStdString(text.value_or("")).toLower();
    QString kept;
    for (const char32_t c : lower.toUcs4()) {
        if (QChar::isLetter(c) || QChar::isNumber(c)) kept += QString::fromUcs4(&c, 1);
    }
    return kept.toStdString();
}

}  // namespace

std::string_view statusName(AlignStatus status) {
    for (const auto& [value, name] : NAMES) {
        if (value == status) return name;
    }
    return "NO_LYRICS";
}

std::optional<AlignStatus> parseStatus(std::string_view name) {
    for (const auto& [value, known] : NAMES) {
        if (known == name) return value;
    }
    return std::nullopt;
}

bool outdated(const AlignRecord& record, int currentAlignVersion) {
    const bool aligned = record.status == AlignStatus::Ready || record.status == AlignStatus::Rejected;
    return aligned && record.meanScore.has_value() && record.alignVersion < currentAlignVersion;
}

std::string matchKey(const Song& song) {
    if (song.musicBrainzId && !QString::fromStdString(*song.musicBrainzId).trimmed().isEmpty()) {
        return "mbid:" + *song.musicBrainzId;
    }
    return "tag:" + normalise(song.artist) + "|" + normalise(song.title) + "|" +
           std::to_string(song.durationSec.value_or(0));
}

std::string sourceHash(const Lyrics& lyrics) {
    QCryptographicHash sha(QCryptographicHash::Sha256);
    auto add = [&sha](std::string_view text) { sha.addData(QByteArrayView(text.data(), std::ssize(text))); };
    add(lyrics.synced ? "true" : "false");
    for (const LyricLine& line : lyrics.lines) {
        add("\n");
        add(line.startMs ? std::to_string(*line.startMs) : "-");
        add("\t");
        add(line.text);
    }
    return sha.result().toHex().toStdString();
}

}  // namespace apollo::aligner
