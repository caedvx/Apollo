// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/lyrics/lyrics_feed.hpp"

#include <QCoreApplication>
#include <QPointer>
#include <algorithm>
#include <exception>

#include "apollo/services/exec/cancel.hpp"
#include "apollo/services/lyrics/lyrics_service.hpp"

namespace apollo::ui::lyrics {

std::optional<Lyrics> ServiceLyrics::lyrics(const Song& song) { return service_.lyrics(song); }

void ServiceLyrics::upgrades(const Song& song, const OnUpgrade& onUpgrade) { service_.upgrades(song, onUpgrade); }

namespace {

/// Runs `apply` on the UI thread, unless the loader is gone by then.
template <typename Apply>
void postBack(QPointer<LyricsLoader> loader, Apply apply) {
    QMetaObject::invokeMethod(
        QCoreApplication::instance(), [loader, apply = std::move(apply)]() mutable {
            if (loader) apply(*loader);
        },
        Qt::QueuedConnection);
}

}  // namespace

LyricsLoader::~LyricsLoader() { stop_.request_stop(); }

void LyricsLoader::setFeed(LyricsFeed* feed) {
    stop();
    feed_ = feed;
}

void LyricsLoader::stop() {
    stop_.request_stop();
    ++generation_;
    status_ = Status::Idle;
    songId_.clear();
    found_.reset();
    upgrade_.reset();
}

const Lyrics* LyricsLoader::lyrics() const {
    if (upgrade_) return &*upgrade_;
    return found_ ? &*found_ : nullptr;
}

void LyricsLoader::load(const std::optional<Song>& song) {
    stop();
    songId_ = song ? song->id : std::string();
    if (!song || !feed_) {
        status_ = Status::None;
        emit changed();
        return;
    }
    status_ = Status::Loading;
    stop_ = std::stop_source();
    const int generation = generation_;
    LyricsSource* source = &feed_->source();
    QPointer<LyricsLoader> self(this);

    // Exceptions stay in the job: a failed lookup is "no lyrics", and a cancelled one (the song changed) is dropped.
    feed_->work().post([self, source, song = *song, generation] {
        std::optional<Lyrics> found;
        try {
            found = source->lyrics(song);
        } catch (const std::exception&) {
            if (services::currentStop().stop_requested()) return;
        }
        if (services::currentStop().stop_requested()) return;
        postBack(self, [generation, found = std::move(found)](LyricsLoader& loader) mutable {
            loader.found(generation, std::move(found));
        });
    }, stop_.get_token());

    feed_->work().post([self, source, song = *song, generation] {
        try {
            source->upgrades(song, [self, generation](const Lyrics& better) {
                postBack(self, [generation, better](LyricsLoader& loader) { loader.upgraded(generation, better); });
            });
        } catch (const std::exception&) {
        }
    }, stop_.get_token());
    emit changed();
}

void LyricsLoader::found(int generation, std::optional<Lyrics> lyrics) {
    if (generation != generation_) return;
    const bool words = lyrics && std::ranges::any_of(lyrics->lines, [](const LyricLine& l) { return !tokens(l.text).empty(); });
    if (words) found_ = std::move(lyrics);
    if (!upgrade_) status_ = words ? Status::Ready : Status::None;
    emit changed();
}

void LyricsLoader::upgraded(int generation, Lyrics lyrics) {
    if (generation != generation_) return;
    upgrade_ = std::move(lyrics);
    status_ = Status::Ready;
    emit changed();
}

}  // namespace apollo::ui::lyrics
