// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>

#include "apollo/lyrics/lyrics.hpp"
#include "apollo/model/models.hpp"
#include "apollo/services/exec/executor.hpp"

namespace apollo::services {
class LyricsService;
}

namespace apollo::ui::lyrics {

/// Where lyrics come from (LyricsView LyricsSource). Both calls block, so they only ever run on a worker.
class LyricsSource {
public:
    using OnUpgrade = std::function<void(const Lyrics&)>;
    virtual ~LyricsSource() = default;
    /// The song's lyrics, or none.
    virtual std::optional<Lyrics> lyrics(const Song& song) = 0;
    /// Better (word-timed) versions that arrive after the first result; returns when there will be no more.
    virtual void upgrades(const Song&, const OnUpgrade&) {}
};

/// The app's source: the session's LyricsService (server lyrics, online fallback, word upgrades from the aligner).
class ServiceLyrics : public LyricsSource {
public:
    explicit ServiceLyrics(services::LyricsService& service) : service_(service) {}
    std::optional<Lyrics> lyrics(const Song& song) override;
    void upgrades(const Song& song, const OnUpgrade& onUpgrade) override;

private:
    services::LyricsService& service_;
};

/// A source with the workers it runs on. The workers are declared last, so they stop before the source goes away.
class LyricsFeed {
public:
    explicit LyricsFeed(std::unique_ptr<LyricsSource> source, int threads = 2)
        : source_(std::move(source)), work_(threads) {}

    LyricsSource& source() { return *source_; }
    services::Executor& work() { return work_; }

private:
    std::unique_ptr<LyricsSource> source_;
    services::Executor work_;
};

/// Loads one song's lyrics at a time on the feed's workers and reports back on the UI thread (the two produceState
/// blocks of LyricsView): first the lyrics, then any upgrades. Loading another song, or stop(), cancels the jobs
/// still running and ignores anything they still send.
class LyricsLoader : public QObject {
    Q_OBJECT

public:
    enum class Status { Idle, Loading, None, Ready };

    explicit LyricsLoader(QObject* parent = nullptr) : QObject(parent) {}
    ~LyricsLoader() override;

    void setFeed(LyricsFeed* feed);
    /// Starts on `song` (none: "nothing playing").
    void load(const std::optional<Song>& song);
    /// Cancels the jobs; the status goes back to Idle.
    void stop();

    Status status() const { return status_; }
    /// Which song the status is about.
    const std::string& songId() const { return songId_; }
    /// The newest version: an upgrade if one came, else the first result. Null unless Ready.
    const Lyrics* lyrics() const;

signals:
    void changed();

private:
    void found(int generation, std::optional<Lyrics> lyrics);
    void upgraded(int generation, Lyrics lyrics);

    LyricsFeed* feed_ = nullptr;
    std::stop_source stop_;
    int generation_ = 0;
    Status status_ = Status::Idle;
    std::string songId_;
    std::optional<Lyrics> found_;
    std::optional<Lyrics> upgrade_;
};

}  // namespace apollo::ui::lyrics
