// SPDX-License-Identifier: AGPL-3.0-or-later
// Before any Qt header: Qt defines `signals` as a macro, which would break the apollo::signals namespace.
#include "apollo/taste/signals.hpp"

namespace {
constexpr auto isEarlySkip = &apollo::signals::isEarlySkip;
constexpr auto isFullPlay = &apollo::signals::isFullPlay;
}  // namespace

#include "apollo/services/player/player_controller.hpp"

#include <QVariantList>
#include <QVariantMap>
#include <algorithm>
#include <chrono>
#include <exception>
#include <future>
#include <unordered_set>

#include "apollo/error.hpp"
#include "apollo/services/eq/eq_lavfi.hpp"
#include "apollo/services/exec/cancel.hpp"
namespace apollo::services {

namespace {

std::optional<double> asDouble(const QVariant& v) {
    const int type = v.metaType().id();
    if (type == QMetaType::Double || type == QMetaType::LongLong) return v.toDouble();
    return std::nullopt;
}

std::optional<bool> asBool(const QVariant& v) {
    if (v.metaType().id() == QMetaType::Bool) return v.toBool();
    return std::nullopt;
}

std::int64_t entryId(const QVariant& reply) {
    const QVariantMap map = reply.toMap();
    auto it = map.find("playlist_entry_id");
    return it == map.end() ? -1 : it->toLongLong();
}

std::vector<std::string> idsOf(const std::vector<Song>& songs) {
    std::vector<std::string> ids;
    for (const auto& s : songs) ids.push_back(s.id);
    return ids;
}

std::unordered_set<std::string> idSet(const std::vector<Song>& songs) {
    std::unordered_set<std::string> ids;
    for (const auto& s : songs) ids.insert(s.id);
    return ids;
}

std::int64_t nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

}  // namespace

template <typename T>
T PlayerController::onUiThread(std::function<T()> fn) {
    // The promise is shared so a late UI-thread run after the worker gave up still has somewhere to write.
    auto promise = std::make_shared<std::promise<T>>();
    auto future = promise->get_future();
    QMetaObject::invokeMethod(
        this,
        [promise, fn = std::move(fn)] {
            try {
                promise->set_value(fn());
            } catch (...) {
                promise->set_exception(std::current_exception());
            }
        },
        Qt::QueuedConnection);
    // Never block outright: the UI thread may be joining this worker during shutdown.
    while (future.wait_for(std::chrono::milliseconds(20)) != std::future_status::ready) throwIfStopped();
    try {
        return future.get();
    } catch (const ApiError&) {
        throw;
    } catch (const std::exception& e) {
        throw ApiError{e.what()};
    }
}

/// Queue edits from a Continuous Play top-up; dropped when the queue was replaced meanwhile.
class PlayerController::TopUpQueue : public QueueControl {
public:
    TopUpQueue(PlayerController& player, int generation) : player_(&player), generation_(generation) {}

    int currentIndex() override {
        auto* p = player_;
        return p->onUiThread<int>([p] { return p->state_.index; });
    }
    std::vector<std::string> queueIds() override {
        auto* p = player_;
        return p->onUiThread<std::vector<std::string>>([p] { return idsOf(p->state_.queue); });
    }
    void removeRange(int from, int toExclusive) override {
        auto* p = player_;
        p->onUiThread<bool>([p, gen = generation_, from, toExclusive] {
            if (p->generation_ == gen) p->removeAt(from, toExclusive);
            return true;
        });
    }
    void enqueue(const std::vector<Song>& songs) override {
        auto* p = player_;
        p->onUiThread<bool>([p, gen = generation_, songs] {
            if (p->generation_ == gen) p->insertAt(static_cast<int>(p->state_.queue.size()), songs);
            return true;
        });
    }

private:
    PlayerController* player_;
    int generation_;
};

PlayerController::PlayerController(SubsonicApi& api, MixEngine& engine, ContinuousPlay& continuous,
                                   std::function<Config()> config, Taste& taste, PlayerOptions options,
                                   QObject* parent)
    : PlayerActions(parent),
      api_(api),
      engine_(engine),
      continuous_(continuous),
      config_(std::move(config)),
      taste_(taste),
      options_(std::move(options)) {
    state_.volume = std::clamp(config_().volume, 0, 100);
}

PlayerController::~PlayerController() {
    mixStop_.request_stop();
    topUpStop_.request_stop();
    mixExec_.stop();
    topUpExec_.stop();
    scrobbleExec_.stop();
    probeExec_.stop();
    mpv_.reset();
    releaseOutput();
}

std::vector<std::string> PlayerController::mpvArgs() const {
    std::vector<std::string> args = {
        "--idle=yes",       "--no-video",           "--no-terminal",    "--audio-display=no",
        "--volume=" + std::to_string(state_.volume), "--volume-max=100", "--replaygain=no",
        "--gapless-audio=weak", "--prefetch-playlist=yes", "--config=no", "--load-scripts=no",
    };
    for (auto& a : options_.outputArgs(config_())) args.push_back(std::move(a));
    for (const auto& a : options_.extraMpvArgs) args.push_back(a);
    return args;
}

void PlayerController::submit(std::function<void()> op) {
    QMetaObject::invokeMethod(
        this,
        [this, op = std::move(op)] {
            try {
                op();
            } catch (const std::exception& e) {
                const std::string message = e.what();
                update([&](PlayerState& s) { s.error = message; });
            }
        },
        Qt::QueuedConnection);
}

void PlayerController::update(const std::function<void(PlayerState&)>& change) {
    PlayerState next = state_;
    change(next);
    if (next == state_) return;
    state_ = std::move(next);
    emit stateChanged();
}

void PlayerController::ensureOutput() {
    const Config config = config_();
    if (reservation_ || config.outputMode != OutputMode::Exclusive) return;
    reservation_ = options_.reserveOutput(config);
}

void PlayerController::releaseOutput() { reservation_.reset(); }

Mpv* PlayerController::livePlayer() { return mpv_ && mpv_->alive() ? mpv_.get() : nullptr; }

Mpv& PlayerController::player() {
    if (Mpv* m = livePlayer()) return *m;
    ensureOutput();
    mpv_ = std::make_unique<Mpv>(mpvArgs());
    connect(mpv_.get(), &Mpv::event, this, &PlayerController::onEvent);
    const char* observed[] = {"playlist-pos", "pause",        "time-pos",        "duration",
                              "idle-active",  "audio-params", "audio-out-params"};
    std::uint64_t id = 1;
    for (const char* name : observed) mpv_->observe(id++, name);
    eqInstalled_ = false;
    applyEq(*mpv_);
    return *mpv_;
}

std::string PlayerController::url(const Song& song) {
    std::string u = api_.streamUrl(song.id);
    urlToId_[u] = song.id;
    return u;
}

int PlayerController::indexOfCurrent() const {
    if (!currentEntry_) return -1;
    auto it = std::ranges::find(entries_, *currentEntry_);
    return it == entries_.end() ? -1 : static_cast<int>(it - entries_.begin());
}

void PlayerController::loadAll(const std::vector<Song>& songs, int startIndex, std::int64_t startMs) {
    ensureOutput();
    Mpv& m = player();
    ++generation_;
    userActed();
    awaitingStart_ = true;
    m.command({"stop"});
    entries_.clear();
    currentEntry_.reset();
    // Each song joins the queue as soon as mpv has it, so a failing loadfile leaves both lists the same length.
    std::vector<Song> loaded;
    auto commit = [&] {
        const int last = std::max(static_cast<int>(loaded.size()) - 1, 0);
        update([&](PlayerState& s) {
            s.queue = loaded;
            s.index = std::clamp(startIndex, 0, last);
            s.positionMs = 0;
            s.durationMs = 0;
            s.error.reset();
        });
    };
    try {
        for (int i = 0; i < static_cast<int>(songs.size()); ++i) {
            const Song& song = songs[static_cast<std::size_t>(i)];
            std::vector<std::string> load = {"loadfile", url(song), "append"};
            if (i == startIndex && startMs > 0) {
                const std::string start = "start=" + eq_lavfi::formatDouble(static_cast<double>(startMs) / 1000.0);
                load.insert(load.end(), {"-1", start});
            }
            entries_.push_back(entryId(m.command(load)));
            loaded.push_back(song);
        }
    } catch (...) {
        commit();
        throw;
    }
    commit();
    if (!songs.empty()) {
        m.command({"playlist-play-index", std::to_string(startIndex)});
        m.setProperty("pause", "no");
    }
}

void PlayerController::insertAt(int position, const std::vector<Song>& songs) {
    Mpv& m = player();
    std::vector<Song> q = state_.queue;
    const int size = static_cast<int>(q.size());
    const int at = std::clamp(position, 0, size);
    const auto entryAt = std::min(static_cast<std::size_t>(at), entries_.size());
    // As in loadAll: whatever mpv accepted before a failure is kept in the queue too.
    int added = 0;
    auto commit = [&] {
        q.insert(q.begin() + at, songs.begin(), songs.begin() + added);
        const int current = indexOfCurrent();
        update([&](PlayerState& s) {
            s.queue = std::move(q);
            if (current >= 0) s.index = current;
        });
    };
    try {
        for (const Song& s : songs) {
            std::vector<std::string> load = {"loadfile", url(s)};
            if (at >= size) {
                load.push_back("append");
            } else {
                load.push_back("insert-at");
                load.push_back(std::to_string(at + added));
            }
            const auto id = entryId(m.command(load));
            entries_.insert(entries_.begin() + static_cast<std::ptrdiff_t>(entryAt) + added, id);
            ++added;
        }
    } catch (...) {
        commit();
        throw;
    }
    commit();
}

void PlayerController::removeAt(int from, int toExclusive) {
    Mpv& m = player();
    const int count = toExclusive - from;
    for (int i = 0; i < count; ++i) m.command({"playlist-remove", std::to_string(from)});
    std::vector<Song> q = state_.queue;
    for (int i = 0; i < count; ++i) q.erase(q.begin() + from);
    for (int i = 0; i < count; ++i)
        if (from < static_cast<int>(entries_.size())) entries_.erase(entries_.begin() + from);
    const int current = indexOfCurrent();
    update([&](PlayerState& s) {
        s.queue = std::move(q);
        s.index = current;
    });
}

void PlayerController::leaving(bool userSkip) {
    const Song* song = state_.current();
    if (song == nullptr || !taste_.isPicked(song->id)) return;
    const std::int64_t dur =
        state_.durationMs > 0 ? state_.durationMs : static_cast<std::int64_t>(song->durationSec.value_or(0)) * 1000;
    if (userSkip && isEarlySkip(state_.positionMs, dur)) taste_.skipped(*song);
    else if (isFullPlay(state_.positionMs, dur)) taste_.playedThrough(*song);
}

void PlayerController::userActed() {
    failedEntry_.reset();
    ++userActions_;
}

void PlayerController::cancelMixAndTopUp() {
    mixStop_.request_stop();
    mixStop_ = std::stop_source{};
    topUpStop_.request_stop();
    topUpStop_ = std::stop_source{};
    ++mixId_;
    mixActive_ = false;
}

void PlayerController::startMix(const std::string& seedId, SeedType type, int count,
                                std::function<void(const std::vector<Song>&)> onBatch, std::function<void()> onDone) {
    cancelMixAndTopUp();
    const int id = mixId_;
    mixActive_ = true;
    mixExec_.post(
        [this, id, seedId, type, count, onBatch = std::move(onBatch), onDone = std::move(onDone)] {
            try {
                engine_.instantMix(seedId, type, count, [&](const std::vector<Song>& batch) {
                    submit([this, id, batch, onBatch] {
                        if (id == mixId_) onBatch(batch);
                    });
                });
            } catch (...) {
                // Cancelled or failed: the mix still has to end below.
            }
            submit([this, id, onDone] {
                if (id != mixId_) return;
                mixActive_ = false;
                onDone();
            });
        },
        mixStop_.get_token());
}

void PlayerController::playQueue(const std::vector<Song>& songs, int startIndex) {
    leaving(false);
    taste_.handQueued(idsOf(songs));
    cancelMixAndTopUp();
    submit([this, songs, startIndex] {
        loadAll(songs, startIndex);
        update([](PlayerState& s) { s.mixSeed.reset(); });
    });
}

void PlayerController::playNext(const std::vector<Song>& songs) {
    taste_.handQueued(idsOf(songs));
    submit([this, songs] { insertAt(state_.index + 1, songs); });
    emit notice(songs.size() == 1 ? QString::fromStdString("Playing next: " + songs[0].title)
                                  : QStringLiteral("Playing %1 songs next").arg(songs.size()));
}

void PlayerController::enqueue(const std::vector<Song>& songs) {
    taste_.handQueued(idsOf(songs));
    submit([this, songs] {
        if (state_.queue.empty()) loadAll(songs, 0);
        else insertAt(static_cast<int>(state_.queue.size()), songs);
    });
    emit notice(songs.size() == 1 ? QString::fromStdString("Added to queue: " + songs[0].title)
                                  : QStringLiteral("Added %1 songs to the queue").arg(songs.size()));
}

void PlayerController::mixFromCurrent() {
    const Song* playing = state_.current();
    if (playing == nullptr) return;
    const Song current = *playing;
    auto added = std::make_shared<int>(0);
    startMix(
        current.id, SeedType::Track, MIX_FROM_CURRENT,
        [this, current, added](const std::vector<Song>& batch) {
            std::vector<Song> fresh;
            for (const auto& s : batch)
                if (s.id != current.id) fresh.push_back(s);
            if (fresh.empty()) return;
            const bool first = *added == 0;
            *added += static_cast<int>(fresh.size());
            const int at = state_.index + 1;
            if (first) {
                if (at < static_cast<int>(state_.queue.size())) removeAt(at, static_cast<int>(state_.queue.size()));
                const auto played = idSet(state_.queue);
                std::vector<Song> add;
                for (const auto& s : fresh)
                    if (!played.contains(s.id)) add.push_back(s);
                insertAt(at, add);
                update([&](PlayerState& s) { s.mixSeed = current.title; });
            } else {
                const auto queued = idSet(state_.queue);
                std::vector<Song> add;
                for (const auto& s : fresh)
                    if (!queued.contains(s.id)) add.push_back(s);
                if (!add.empty()) insertAt(static_cast<int>(state_.queue.size()), add);
            }
        },
        [this, current, added] {
            if (*added == 0) {
                update([&](PlayerState& s) { s.error = "No similar songs found for " + current.title; });
            } else {
                emit notice(QString::fromStdString("Mix from " + current.title + " · " + std::to_string(*added) +
                                                   " songs"));
            }
        });
}

void PlayerController::mixFrom(const std::string& seedId, SeedType type, const std::optional<std::string>& label) {
    leaving(false);
    auto first = std::make_shared<bool>(true);
    startMix(
        seedId, type, MIX_FROM_PICK,
        [this, first, label](const std::vector<Song>& batch) {
            if (*first) {
                *first = false;
                loadAll(batch, 0);
                const std::string seed = label.value_or(batch.front().title);
                update([&](PlayerState& s) { s.mixSeed = seed; });
            } else {
                const auto queued = idSet(state_.queue);
                std::vector<Song> add;
                for (const auto& s : batch)
                    if (!queued.contains(s.id)) add.push_back(s);
                if (!add.empty()) insertAt(static_cast<int>(state_.queue.size()), add);
            }
        },
        [this, first, label, seedId] {
            if (*first) {
                const std::string message = "No similar songs found for " + label.value_or(seedId);
                update([&](PlayerState& s) { s.error = message; });
            } else {
                emit notice(QString::fromStdString("Mix from " + label.value_or("your pick")));
            }
        });
}

void PlayerController::toggle() {
    submit([this] {
        userActed();
        player().command({"cycle", "pause"});
    });
}

void PlayerController::next() {
    submit([this] {
        if (state_.index < static_cast<int>(state_.queue.size()) - 1) {
            userActed();
            leaving(true);
            player().command({"playlist-next"});
            awaitingStart_ = true;
        }
    });
}

void PlayerController::previous() {
    submit([this] {
        userActed();
        if (state_.positionMs > 3'000 || state_.index == 0) player().command({"seek", "0", "absolute"});
        else {
            player().command({"playlist-prev"});
            awaitingStart_ = true;
        }
    });
}

void PlayerController::seek(std::int64_t ms) {
    submit([this, ms] {
        player().command({"seek", eq_lavfi::formatDouble(static_cast<double>(ms) / 1000.0), "absolute"});
    });
}

void PlayerController::setVolume(int percent) {
    const int v = std::clamp(percent, 0, 100);
    if (v == state_.volume) return;
    update([&](PlayerState& s) { s.volume = v; });
    options_.saveVolume(v);
    submit([this, v] {
        if (Mpv* m = livePlayer()) m->setProperty("volume", std::to_string(v));
    });
}

void PlayerController::jumpTo(int index) {
    submit([this, index] {
        if (index != state_.index) leaving(true);
        userActed();
        player().command({"playlist-play-index", std::to_string(index)});
        awaitingStart_ = true;
    });
}

void PlayerController::setEq(const std::optional<EqProfile>& profile, bool autoPreamp) {
    eqProfile_ = profile;
    eqAuto_ = autoPreamp;
    submit([this] {
        if (Mpv* m = livePlayer()) applyEq(*m);
    });
}

void PlayerController::applyEq(Mpv& m) {
    const auto graph = eq_lavfi::build(eqProfile_, eqRate_, eqAuto_);
    if (!graph) {
        if (eqInstalled_) m.setProperty("af", "");
        eqInstalled_ = false;
    } else if (!eqInstalled_) {
        m.setProperty("af", std::string("@") + eq_lavfi::LABEL + ":lavfi=[" + *graph + "]");
        eqInstalled_ = true;
        eqSent_.clear();
        for (const auto& c : eq_lavfi::commands(*eqProfile_, eqRate_, eqAuto_)) eqSent_[{c.target, c.name}] = c.value;
    } else {
        for (const auto& c : eq_lavfi::commands(*eqProfile_, eqRate_, eqAuto_)) {
            auto& sent = eqSent_[{c.target, c.name}];
            if (sent == c.value) continue;
            m.command({"af-command", eq_lavfi::LABEL, c.name, c.value, c.target});
            sent = c.value;
            ++eqCommandsSentForTest;
        }
    }
    update([&](PlayerState& s) {
        if (s.path) s.path->eqOn = eqInstalled_;
    });
}

void PlayerController::restartOutput() {
    submit([this] {
        const PlayerState s = state_;
        mpv_.reset();
        releaseOutput();
        update([](PlayerState& st) { st.error.reset(); });
        if (!s.queue.empty() && s.index >= 0) loadAll(s.queue, s.index, s.positionMs);
        else player();
    });
}

void PlayerController::onTrackStarted(int index) {
    if (index < 0 || index >= static_cast<int>(state_.queue.size())) return;
    const Song song = state_.queue[static_cast<std::size_t>(index)];
    submitted_ = false;
    announced_ = false;
    if (config_().continuousPlay && index >= static_cast<int>(state_.queue.size()) - 2 && !mixActive_) {
        const int gen = generation_;
        topUpExec_.post(
            [this, gen, song] {
                TopUpQueue queue(*this, gen);
                try {
                    continuous_.topUp(queue, song);
                } catch (const ApiError&) {
                }
            },
            topUpStop_.get_token());
    }
}

void PlayerController::maybeSubmitScrobble(std::int64_t posMs) {
    const Song* song = state_.current();
    if (song == nullptr) return;
    const std::string id = song->id;
    if (!announced_ && posMs > 0) {
        announced_ = true;
        scrobbleExec_.post([this, id] {
            try {
                api_.scrobble(id, false, std::nullopt);
            } catch (const std::exception&) {
            }
        });
    }
    if (submitted_) return;
    const std::int64_t durMs =
        state_.durationMs > 0 ? state_.durationMs : static_cast<std::int64_t>(song->durationSec.value_or(0)) * 1000;
    if (durMs <= 0) return;
    if (posMs >= std::min(durMs / 2, SCROBBLE_CAP_MS)) {
        submitted_ = true;
        const std::int64_t at = nowMs();
        scrobbleExec_.post([this, id, at] {
            try {
                api_.scrobble(id, true, at);
            } catch (const std::exception&) {
            }
        });
    }
}

void PlayerController::onEvent(const MpvEvent& e) {
    if (e.name == "start-file") {
        if (failedEntry_) {
            // mpv moved on by itself after a failure; the stop queued for it ends this file too.
            failedEntry_ = e.entryId;
            return;
        }
        currentEntry_ = e.entryId;
        const int index = indexOfCurrent();
        if (index < 0) return;
        awaitingStart_ = false;
        hadPlayback_ = true;
        update([&](PlayerState& s) {
            s.index = index;
            s.positionMs = 0;
            s.durationMs = 0;
            s.path.reset();
        });
        onTrackStarted(index);
        return;
    }
    if (e.name == "end-file") {
        // An entry of a replaced queue, or one that already failed, has nothing more to say.
        const auto at = static_cast<std::size_t>(std::ranges::find(entries_, e.entryId) - entries_.begin());
        if (at >= entries_.size() || at >= state_.queue.size() || e.entryId == failedEntry_) return;
        const Song& song = state_.queue[at];
        if (e.reason == "eof" && !awaitingStart_ && taste_.isPicked(song.id))
            taste_.playedThrough(song);
        if (e.reason == "error") {
            const std::string why = e.fileError.empty() ? "unknown error" : e.fileError;
            update([&](PlayerState& s) {
                s.playing = false;
                s.error = "Playback failed: " + why;
            });
            failedEntry_ = e.entryId;
            // Deferred like any other mpv call, so a failing stop lands in state().error. keep-playlist leaves
            // mpv's playlist in step with the queue, so the user can pick another song.
            submit([this, actions = userActions_] {
                if (actions != userActions_) return;
                if (Mpv* m = livePlayer()) m->command({"stop", "keep-playlist"});
            });
        }
        return;
    }
    if (e.name != "property-change") return;

    if (failedEntry_ && (e.property == "pause" || e.property == "time-pos" || e.property == "duration")) return;
    if (awaitingStart_ && (e.property == "time-pos" || e.property == "duration")) return;
    if (e.property == "pause") {
        const auto paused = asBool(e.data);
        if (!paused) return;
        paused_ = *paused;
        update([&](PlayerState& s) { s.playing = !paused_ && s.index >= 0; });
    } else if (e.property == "time-pos") {
        const auto sec = asDouble(e.data);
        if (!sec) return;
        const auto ms = static_cast<std::int64_t>(*sec * 1000);
        update([&](PlayerState& s) {
            s.positionMs = ms;
            s.playing = !paused_;
        });
        maybeSubmitScrobble(ms);
    } else if (e.property == "duration") {
        const auto sec = asDouble(e.data);
        if (!sec) return;
        update([&](PlayerState& s) { s.durationMs = static_cast<std::int64_t>(*sec * 1000); });
    } else if (e.property == "idle-active") {
        if (asBool(e.data) != true) return;
        failedEntry_.reset();
        update([](PlayerState& s) { s.playing = false; });
        if (reservation_ && hadPlayback_) {
            submit([this] {
                if (mpv_ && mpv_->getProperty("idle-active") == QVariant(true)) {
                    hadPlayback_ = false;
                    mpv_.reset();
                    releaseOutput();
                }
            });
        }
        if (onIdleForTest) onIdleForTest();
    } else if (e.property == "audio-params" || e.property == "audio-out-params") {
        updatePath(e.property, e.data);
    }
}

void PlayerController::updatePath(const std::string& name, const QVariant& data) {
    const QVariantMap obj = data.toMap();
    std::optional<int> rate;
    std::optional<std::string> format;
    if (auto it = obj.find("samplerate"); it != obj.end() && it->canConvert<int>()) rate = it->toInt();
    if (auto it = obj.find("format"); it != obj.end()) format = it->toString().toStdString();
    const bool audioParams = name == "audio-params";

    if (audioParams && rate && *rate != eqRate_) {
        eqRate_ = *rate;
        if (eqInstalled_) {
            submit([this] {
                if (Mpv* m = livePlayer()) applyEq(*m);
            });
        }
    }
    const Config config = config_();
    const bool exclusive = config.outputMode == OutputMode::Exclusive;
    update([&](PlayerState& s) {
        const Song* song = s.current();
        AudioPath base = s.path.value_or(AudioPath{
            song ? song->suffix : std::nullopt,
            song ? song->samplingRate : std::nullopt,
            song ? song->bitDepth : std::nullopt,
            std::nullopt,
            std::nullopt,
            eqInstalled_,
        });
        AudioPath p = base;
        if (audioParams) {
            if (rate) p.fileRate = rate;
            if (song && song->suffix) p.fileFormat = song->suffix;
            if (song && song->bitDepth) p.fileBits = song->bitDepth;
        } else if (!options_.deviceRateProbe) {
            p.deviceRate = rate;
            p.deviceFormat = format;
        }
        std::optional<std::string> rateError;
        if (exclusive && !audioParams)
            rateError = exclusiveRateError(p.fileRate, p.deviceRate, options_.deviceLabel(config));
        p.eqOn = eqInstalled_;
        s.path = p;
        if (rateError) s.error = rateError;
    });

    if (!audioParams && options_.deviceRateProbe) {
        probeExec_.post([this, probe = options_.deviceRateProbe] {
            // The destructor joins this thread: skip the probe once stopping, and drop a result that came too late.
            // The probe itself can't be interrupted, so the worst case is its own bounded process calls.
            std::optional<DeviceRate> hw;
            try {
                cancellableSleep(std::chrono::milliseconds(PROBE_DELAY_MS));
                if (currentStop().stop_requested()) return;
                hw = probe();
            } catch (const ApiError&) {
            }
            if (!hw || currentStop().stop_requested()) return;
            QMetaObject::invokeMethod(
                this,
                [this, hw = *hw] {
                    const Config config = config_();
                    update([&](PlayerState& s) {
                        if (!s.path) return;
                        AudioPath withHw = *s.path;
                        withHw.deviceRate = hw.rate;
                        withHw.deviceFormat = hw.format;
                        std::optional<std::string> rateError;
                        if (config.outputMode == OutputMode::Exclusive)
                            rateError = exclusiveRateError(withHw.fileRate, withHw.deviceRate,
                                                           options_.deviceLabel(config));
                        s.path = withHw;
                        if (rateError) s.error = rateError;
                    });
                },
                Qt::QueuedConnection);
        });
    }
}

bool PlayerController::mpvAliveForTest() const { return mpv_ && mpv_->alive(); }

QVariant PlayerController::mpvPropertyForTest(const std::string& name) { return player().getProperty(name); }

std::vector<std::string> PlayerController::mpvPlaylistIdsForTest() {
    std::vector<std::string> ids;
    for (const QVariant& entry : player().getProperty("playlist").toList()) {
        const std::string file = entry.toMap().value("filename").toString().toStdString();
        auto it = urlToId_.find(file);
        ids.push_back(it == urlToId_.end() ? "?" : it->second);
    }
    return ids;
}

}  // namespace apollo::services
