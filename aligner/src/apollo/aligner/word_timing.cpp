// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/word_timing.hpp"

#include <QList>
#include <QString>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace apollo::aligner {

namespace {

constexpr std::int64_t PAD_MS = 300;

// Unicode whitespace (White_Space, plus the information separators U+001C-U+001F); all in the Basic Multilingual
// Plane, so one UTF-16 unit each.
bool isSpace(char16_t c) {
    return (c >= 0x09 && c <= 0x0D) || (c >= 0x1C && c <= 0x20) || c == 0x85 || c == 0xA0 || c == 0x1680 ||
           (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}

struct Span {
    double startMs = 0;
    double endMs = 0;
    double score = 0;
};

/// One line's word spans, or nullopt when its segment couldn't be aligned. A word with nothing to spell has none.
using LineSpans = std::optional<std::vector<std::optional<Span>>>;

struct Segment {
    std::int64_t startMs = 0;
    std::int64_t endMs = 0;
    std::vector<std::size_t> lines;
};

std::vector<Segment> segments(const Lyrics& lyrics, std::int64_t audioMs, bool whole) {
    const auto blank = [](const LyricLine& line) { return splitWords(line.text).empty(); };
    std::vector<Segment> out;
    if (whole || !fullySynced(lyrics)) {
        Segment all{0, audioMs, {}};
        for (std::size_t i = 0; i < lyrics.lines.size(); ++i) {
            if (!blank(lyrics.lines[i])) all.lines.push_back(i);
        }
        if (!all.lines.empty()) out.push_back(std::move(all));
        return out;
    }
    for (std::size_t i = 0; i < lyrics.lines.size(); ++i) {
        if (blank(lyrics.lines[i])) continue;
        const std::int64_t start = *lyrics.lines[i].startMs;
        const std::int64_t end = i + 1 < lyrics.lines.size() ? *lyrics.lines[i + 1].startMs : audioMs;
        out.push_back(Segment{start, std::max(end, start), {i}});
    }
    return out;
}

/// Spans in frames for each word, or nullopt when the window is too short or has nothing to align.
std::optional<std::vector<std::optional<Span>>> alignWindow(const Emission& emission, std::size_t first,
                                                            std::size_t last,
                                                            const std::vector<std::vector<int>>& words, int blank) {
    last = std::min(last, emission.frames);
    std::vector<int> flat;
    for (const auto& word : words) flat.insert(flat.end(), word.begin(), word.end());
    if (flat.empty() || first >= last) return std::nullopt;
    std::size_t repeats = 0;
    for (std::size_t i = 1; i < flat.size(); ++i) repeats += flat[i] == flat[i - 1] ? 1 : 0;
    if (last - first < flat.size() + repeats) return std::nullopt;

    const Emission::View all = emission.view();
    const Emission::View window(all.data_handle() + first * emission.classes, last - first, emission.classes);
    const std::vector<TokenSpan> spans = mergeTokens(forcedAlign(window, flat, blank), blank);

    std::vector<std::optional<Span>> out;
    std::size_t k = 0;
    for (const auto& word : words) {
        if (word.empty()) {
            out.emplace_back();
            continue;
        }
        double frames = 0;
        double weighted = 0;
        for (std::size_t j = k; j < k + word.size(); ++j) {
            const double length = spans[j].end - spans[j].start;
            frames += length;
            weighted += static_cast<double>(spans[j].score) * length;
        }
        out.push_back(Span{static_cast<double>(first) + spans[k].start,
                           static_cast<double>(first) + spans[k + word.size() - 1].end,
                           weighted / std::max(frames, 1.0)});
        k += word.size();
    }
    return out;
}

// Three decimals; an exact tie goes to the even neighbour.
float round3(double score) { return static_cast<float>(std::nearbyint(score * 1000.0) / 1000.0); }

TimedLyrics assemble(const Lyrics& lyrics, const std::vector<LineSpans>& timings, bool synced) {
    TimedLyrics out;
    double cursor = 0;
    for (std::size_t i = 0; i < lyrics.lines.size(); ++i) {
        const LyricLine& line = lyrics.lines[i];
        const std::vector<std::string> texts = splitWords(line.text);
        TimedLine timed{0, line.text, {}};
        for (std::size_t w = 0; w < texts.size(); ++w) {
            const std::optional<Span> span = timings[i] ? (*timings[i])[w] : std::nullopt;
            double start = cursor;
            double end = cursor;
            double score = 0;
            if (span) {
                start = std::max(span->startMs, cursor);
                end = std::max(span->endMs, start);
                score = span->score;
                cursor = end;
            }
            timed.words.push_back(TimedWord{static_cast<std::int64_t>(start), static_cast<std::int64_t>(end),
                                            texts[w], round3(score)});
        }
        if (synced) timed.startMs = *line.startMs;
        else if (!timed.words.empty()) timed.startMs = timed.words.front().startMs;
        else timed.startMs = static_cast<std::int64_t>(cursor);
        out.push_back(std::move(timed));
    }
    return out;
}

// numpy.percentile's default: linear interpolation between the two nearest ranks.
float percentile(std::vector<float> values, double q) {
    std::ranges::sort(values);
    const double rank = q / 100.0 * static_cast<double>(values.size() - 1);
    const auto below = static_cast<std::size_t>(std::floor(rank));
    const std::size_t above = std::min(below + 1, values.size() - 1);
    const double fraction = rank - static_cast<double>(below);
    return static_cast<float>(values[below] + (values[above] - values[below]) * fraction);
}

}  // namespace

std::vector<std::string> splitWords(std::string_view text) {
    const QString line = QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
    std::vector<std::string> words;
    qsizetype start = -1;
    for (qsizetype i = 0; i <= line.size(); ++i) {
        const bool space = i == line.size() || isSpace(line[i].unicode());
        if (space && start >= 0) {
            words.push_back(line.mid(start, i - start).toStdString());
            start = -1;
        } else if (!space && start < 0) {
            start = i;
        }
    }
    return words;
}

std::vector<int> wordTargets(std::string_view word, const Vocabulary& vocab) {
    QString text = QString::fromUtf8(word.data(), static_cast<qsizetype>(word.size())).toLower();
    if (!vocab.ids.contains(U'ё')) text.replace(QChar(u'ё'), QChar(u'е'));
    text.replace(QChar(u'’'), QChar(u'\'')).replace(QChar(u'‘'), QChar(u'\''));
    std::vector<int> targets;
    for (const char32_t c : text.normalized(QString::NormalizationForm_C).toUcs4()) {
        if (const auto it = vocab.ids.find(c); it != vocab.ids.end()) targets.push_back(it->second);
    }
    return targets;
}

bool fullySynced(const Lyrics& lyrics) {
    return lyrics.synced && std::ranges::all_of(lyrics.lines, [](const LyricLine& l) { return l.startMs.has_value(); });
}

TimedLyrics alignPass(const Emission& emission, std::int64_t audioMs, const Lyrics& lyrics, const Vocabulary& vocab,
                      bool whole) {
    const double msPerFrame = static_cast<double>(audioMs) / static_cast<double>(emission.frames);
    std::vector<LineSpans> timings(lyrics.lines.size());
    for (const Segment& segment : segments(lyrics, audioMs, whole)) {
        const double lo = static_cast<double>(std::max<std::int64_t>(0, segment.startMs - PAD_MS));
        const double hi = static_cast<double>(std::min(audioMs, segment.endMs + PAD_MS));
        const auto first = static_cast<std::size_t>(lo / msPerFrame);
        const auto last = std::max(first + 1, static_cast<std::size_t>(hi / msPerFrame));

        std::vector<std::size_t> wordsPerLine;
        std::vector<std::vector<int>> targets;
        for (const std::size_t i : segment.lines) {
            const std::vector<std::string> words = splitWords(lyrics.lines[i].text);
            wordsPerLine.push_back(words.size());
            for (const std::string& word : words) targets.push_back(wordTargets(word, vocab));
        }
        const auto result = alignWindow(emission, first, last, targets, vocab.blank);
        std::size_t k = 0;
        for (std::size_t n = 0; n < segment.lines.size(); ++n) {
            LineSpans& line = timings[segment.lines[n]];
            if (!result) continue;
            line.emplace();
            for (std::size_t w = 0; w < wordsPerLine[n]; ++w, ++k) {
                const std::optional<Span>& span = (*result)[k];
                line->push_back(span ? std::optional(Span{span->startMs * msPerFrame, span->endMs * msPerFrame,
                                                          span->score})
                                     : std::nullopt);
            }
        }
    }
    return assemble(lyrics, timings, !whole && fullySynced(lyrics));
}

TimedLyrics hybrid(const TimedLyrics& whole, const TimedLyrics& windowed, const Lyrics& lyrics,
                   std::int64_t toleranceMs) {
    constexpr std::int64_t NO_NEXT_LINE = 1'000'000'000;
    TimedLyrics out = windowed;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const std::vector<TimedWord>& words = whole[i].words;
        if (words.empty()) continue;
        const std::int64_t lo = *lyrics.lines[i].startMs - toleranceMs;
        const std::int64_t hi = (i + 1 < lyrics.lines.size() ? *lyrics.lines[i + 1].startMs : NO_NEXT_LINE) + toleranceMs;
        if (lo <= words.front().startMs && words.back().endMs <= hi) out[i].words = words;
    }
    std::int64_t cursor = 0;
    for (TimedLine& line : out) {
        for (TimedWord& word : line.words) {
            word.startMs = std::max(word.startMs, cursor);
            word.endMs = std::max(word.endMs, word.startMs);
            cursor = word.endMs;
        }
    }
    return out;
}

std::vector<float> loudnessDb(std::span<const float> audio) {
    constexpr std::size_t HOP = 16 * VOICE_FRAME_MS;
    const std::size_t frames = audio.size() / HOP;
    std::vector<float> db(frames);
    for (std::size_t f = 0; f < frames; ++f) {
        double sum = 0;
        for (const float x : audio.subspan(f * HOP, HOP)) sum += static_cast<double>(x) * x;
        const float rms = static_cast<float>(std::sqrt(sum / HOP)) + 1e-9f;
        db[f] = 20.0f * std::log10(rms);
    }
    if (frames == 0) return db;
    const float reference = percentile(db, 95.0);
    for (float& value : db) value -= reference;
    return db;
}

void extendEnds(TimedLyrics& lyrics, std::span<const float> db, VoiceEnds rule) {
    struct Place {
        std::size_t line;
        std::size_t word;
    };
    std::vector<Place> order;
    for (std::size_t l = 0; l < lyrics.size(); ++l) {
        for (std::size_t w = 0; w < lyrics[l].words.size(); ++w) order.push_back(Place{l, w});
    }
    const auto frameCount = static_cast<std::int64_t>(db.size());
    for (std::size_t k = 0; k < order.size(); ++k) {
        const auto [l, w] = order[k];
        TimedWord& word = lyrics[l].words[w];
        const bool hasNext = k + 1 < order.size();
        const std::int64_t next = hasNext ? lyrics[order[k + 1].line].words[order[k + 1].word].startMs
                                          : word.endMs + rule.capMs;
        const bool lastInLine = w + 1 == lyrics[l].words.size();
        std::int64_t limit = std::min(next, lastInLine ? word.endMs + rule.capMs : word.startMs + rule.capMs);
        limit = std::max(limit, word.endMs);
        if (next - word.endMs <= rule.closeGapMs && hasNext && order[k + 1].line == l) {
            word.endMs = next;
            continue;
        }
        const std::int64_t end = word.endMs;
        std::int64_t f = end / VOICE_FRAME_MS;
        while ((f + 1) * VOICE_FRAME_MS <= limit && f < frameCount && db[static_cast<std::size_t>(f)] > rule.voicedDb) {
            ++f;
        }
        word.endMs = std::max(end, std::min(limit, f * VOICE_FRAME_MS));
    }
}

TimedLyrics timeWords(const Emission& emission, std::int64_t audioMs, const Lyrics& lyrics, const Vocabulary& vocab,
                      std::span<const float> vocals16k) {
    if (emission.frames == 0) throw std::invalid_argument("empty emission");
    const std::vector<float> db = loudnessDb(vocals16k);
    TimedLyrics timed = alignPass(emission, audioMs, lyrics, vocab, true);
    extendEnds(timed, db);
    if (fullySynced(lyrics)) {
        TimedLyrics windowed = alignPass(emission, audioMs, lyrics, vocab, false);
        extendEnds(windowed, db);
        timed = hybrid(timed, windowed, lyrics);
    }
    extendEnds(timed, db);
    return timed;
}

AlignOutput toAlignOutput(const TimedLyrics& timed) {
    AlignOutput out;
    out.lyrics.synced = true;
    for (const TimedLine& line : timed) {
        std::vector<Word> words;
        for (const TimedWord& word : line.words) {
            words.push_back(Word{word.startMs, word.endMs, word.text});
            out.scores.push_back(word.score);
        }
        out.lyrics.lines.push_back(LyricLine{line.startMs, line.text, std::move(words)});
    }
    return out;
}

}  // namespace apollo::aligner
