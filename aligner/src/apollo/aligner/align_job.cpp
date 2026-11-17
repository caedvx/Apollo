// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/align_job.hpp"

#include <algorithm>
#include <numeric>
#include <system_error>
#include <utility>

#include "apollo/aligner/language.hpp"

namespace apollo::aligner {

AlignJob::AlignJob(RecordStore& store, FindLyrics findLyrics, FetchAudio fetchAudio, Aligner& aligner, Gate gate,
                   Clock clock)
    : store_(store),
      findLyrics_(std::move(findLyrics)),
      fetchAudio_(std::move(fetchAudio)),
      aligner_(aligner),
      gate_(gate),
      clock_(std::move(clock)) {}

AlignRecord AlignJob::run(const Song& song) {
    const std::optional<Lyrics> lyrics = findLyrics_(song);
    if (!lyrics) return keep(record(song, "", AlignStatus::NoLyrics));
    const std::string hash = sourceHash(*lyrics);
    if (lyrics->hasWords()) return keep(record(song, hash, AlignStatus::Ready, lyrics));
    if (auto current = store_.isCurrent(song, *lyrics)) return *current;

    const auto language = detectLanguage(*lyrics);
    if (!language) {
        const AlignRecord unsupported = record(song, hash, AlignStatus::UnsupportedLanguage);
        store_.put(unsupported);
        return unsupported;
    }

    const std::filesystem::path audio = fetchAudio_(song);
    // RAII: the downloaded file goes away however align() leaves, return or throw.
    struct DeleteFile {
        std::filesystem::path path;
        ~DeleteFile() {
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
        }
    } cleanup{audio};
    AlignOutput out = aligner_.align(audio, *lyrics, *language);

    const auto& scores = out.scores;
    const float count = static_cast<float>(scores.size());
    const float mean = scores.empty() ? 0.0f : std::accumulate(scores.begin(), scores.end(), 0.0f) / count;
    const auto goodCount = std::ranges::count_if(scores, [&](float s) { return s >= gate_.goodScore; });
    const float good = scores.empty() ? 0.0f : static_cast<float>(goodCount) / count;
    const bool ok = mean >= gate_.minMeanScore && good >= gate_.minGoodFraction;

    const AlignRecord result = record(song, hash, ok ? AlignStatus::Ready : AlignStatus::Rejected,
                                      ok ? std::optional(std::move(out.lyrics)) : std::nullopt, language, mean);
    store_.put(result);
    return result;
}

AlignRecord AlignJob::keep(const AlignRecord& fresh) {
    if (auto old = store_.get(fresh.songId)) {
        if (old->status == fresh.status && old->sourceHash == fresh.sourceHash && old->lyrics == fresh.lyrics) {
            return *old;
        }
    }
    store_.put(fresh);
    return fresh;
}

AlignRecord AlignJob::record(const Song& song, const std::string& hash, AlignStatus status, std::optional<Lyrics> lyrics,
                             std::optional<std::string> language, std::optional<float> mean) const {
    return AlignRecord{
        .songId = song.id,
        .matchKey = matchKey(song),
        .sourceHash = hash,
        .status = status,
        .lyrics = std::move(lyrics),
        .language = std::move(language),
        .meanScore = mean,
        .version = clock_(),
        .alignVersion = store_.alignVersion(),
    };
}

}  // namespace apollo::aligner
