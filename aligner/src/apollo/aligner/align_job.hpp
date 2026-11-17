// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "apollo/aligner/align_record.hpp"
#include "apollo/aligner/record_store.hpp"

namespace apollo::aligner {

/// The aligner tool failed for this song (bad exit, timeout, unreadable output, download error).
struct AlignFailed : std::runtime_error {
    using std::runtime_error::runtime_error;
};

/// What decides READY or REJECTED: the mean word score, and the share of words scoring at least goodScore.
struct Gate {
    float minMeanScore = 0.30f;
    float minGoodFraction = 0.40f;
    float goodScore = 0.3f;
};

/// Timed lyrics (every line carries its words) and one score per word, in order.
struct AlignOutput {
    Lyrics lyrics;
    std::vector<float> scores;
};

/// Runs forced alignment of `lyrics` against an audio file. Throws AlignFailed.
class Aligner {
public:
    virtual ~Aligner() = default;
    virtual AlignOutput align(const std::filesystem::path& audio, const Lyrics& lyrics, const std::string& language) = 0;
};

/// Produces and stores the record for one song. Throws on failure; the queue backs off.
class AlignRunner {
public:
    virtual ~AlignRunner() = default;
    virtual AlignRecord run(const Song& song) = 0;
};

/// The whole pipeline for one song: find lyrics, reuse a current record if there is one, otherwise download
/// the audio, run the aligner and grade the result with the Gate.
class AlignJob : public AlignRunner {
public:
    using FindLyrics = std::function<std::optional<Lyrics>(const Song&)>;
    /// Downloads the song to a temp file the job deletes when done.
    using FetchAudio = std::function<std::filesystem::path(const Song&)>;

    AlignJob(RecordStore& store, FindLyrics findLyrics, FetchAudio fetchAudio, Aligner& aligner, Gate gate,
             Clock clock);

    AlignRecord run(const Song& song) override;

private:
    /// Stores `fresh` unless an equal record (same status, source and lyrics) is already there, which is kept so
    /// its version doesn't churn on every library walk.
    AlignRecord keep(const AlignRecord& fresh);
    AlignRecord record(const Song& song, const std::string& hash, AlignStatus status,
                       std::optional<Lyrics> lyrics = std::nullopt, std::optional<std::string> language = std::nullopt,
                       std::optional<float> mean = std::nullopt) const;

    RecordStore& store_;
    FindLyrics findLyrics_;
    FetchAudio fetchAudio_;
    Aligner& aligner_;
    Gate gate_;
    Clock clock_;
};

}  // namespace apollo::aligner
