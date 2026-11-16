// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QVariant>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/mix/continuous_play.hpp"
#include "apollo/mix/mix_engine.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/config/config.hpp"
#include "apollo/services/eq/eq_sink.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/services/output/output_args.hpp"
#include "apollo/services/player/mpv.hpp"
#include "apollo/taste/taste.hpp"

namespace apollo::services {

/// Holds the output device while it lives; releasing it is destroying it. Any owning pointer converts to it,
/// e.g. `std::make_shared<DeviceReservation>(...)`. Null means nothing had to be held.
using OutputHold = std::shared_ptr<void>;

struct PlayerOptions {
    std::function<std::vector<std::string>(const Config&)> outputArgs = [](const Config&) {
        return std::vector<std::string>{"--ao=pipewire"};
    };
    std::vector<std::string> extraMpvArgs;
    /// Takes the output device for exclusive playback; throws with a user-facing message (what()) when it can't.
    std::function<OutputHold(const Config&)> reserveOutput = [](const Config&) { return OutputHold{}; };
    std::function<std::string(const Config&)> deviceLabel = [](const Config& c) { return c.exclusiveDevice; };
    /// Rate/format the hardware is actually running at; when empty, mpv's own output parameters are shown.
    /// Must return within a few seconds: shutdown waits for a probe that is already running.
    std::function<std::optional<DeviceRate>()> deviceRateProbe;
    std::function<void(int)> saveVolume = [](int) {};
};

/// Plays the queue through libmpv. Lives on the UI thread, where every mpv call is made; mixes, top-ups,
/// scrobbles and device probes run on executors and hand their results back with queued calls.
class PlayerController : public PlayerActions, public EqSink {
    Q_OBJECT

public:
    static constexpr int MIX_FROM_CURRENT = 20;
    static constexpr int MIX_FROM_PICK = 30;
    static constexpr std::int64_t SCROBBLE_CAP_MS = 240'000;
    static constexpr std::int64_t PROBE_DELAY_MS = 400;

    PlayerController(SubsonicApi& api, MixEngine& engine, ContinuousPlay& continuous, std::function<Config()> config,
                     Taste& taste = noTaste(), PlayerOptions options = {}, QObject* parent = nullptr);
    /// Stops background work first (joining its threads), then closes mpv and releases the device.
    ~PlayerController() override;

    std::vector<std::string> mpvArgs() const;

    PlayerState state() const override { return state_; }
    void playQueue(const std::vector<Song>& songs, int startIndex) override;
    void mixFromCurrent() override;
    void mixFrom(const std::string& seedId, SeedType type, const std::optional<std::string>& label) override;
    void toggle() override;
    void next() override;
    void previous() override;
    void seek(std::int64_t ms) override;
    void jumpTo(int index) override;
    void playNext(const std::vector<Song>& songs) override;
    void enqueue(const std::vector<Song>& songs) override;
    void setVolume(int percent) override;

    /// Installs the EQ chain once, then applies edits as live filter commands; nullopt removes it for a bit-exact path.
    void setEq(const std::optional<EqProfile>& profile, bool autoPreamp) override;

    /// Recreates mpv with the current output arguments and resumes where playback was.
    void restartOutput();

    // Test hooks.
    std::function<void()> onIdleForTest;
    int eqCommandsSentForTest = 0;
    bool mpvAliveForTest() const;
    QVariant mpvPropertyForTest(const std::string& name);
    std::vector<std::string> mpvPlaylistIdsForTest();

private:
    class TopUpQueue;

    /// Runs op on the UI thread after the current call returns, in order; a failure lands in state().error.
    void submit(std::function<void()> op);
    /// Called on a worker: runs fn on the UI thread and waits for its result, giving up when the job is stopped.
    template <typename T>
    T onUiThread(std::function<T()> fn);
    void update(const std::function<void(PlayerState&)>& change);

    void ensureOutput();
    void releaseOutput();
    Mpv& player();
    Mpv* livePlayer();
    std::string url(const Song& song);
    int indexOfCurrent() const;
    void loadAll(const std::vector<Song>& songs, int startIndex, std::int64_t startMs = 0);
    void insertAt(int position, const std::vector<Song>& songs);
    void removeAt(int from, int toExclusive);
    void leaving(bool userSkip);
    void userActed();
    void cancelMixAndTopUp();
    /// Runs instantMix on the mix executor; onBatch and onDone run on the UI thread unless another mix or queue
    /// replaced this one meanwhile.
    void startMix(const std::string& seedId, SeedType type, int count,
                  std::function<void(const std::vector<Song>&)> onBatch, std::function<void()> onDone);
    void applyEq(Mpv& m);
    void onEvent(const MpvEvent& e);
    void onTrackStarted(int index);
    void maybeSubmitScrobble(std::int64_t posMs);
    void updatePath(const std::string& name, const QVariant& data);

    SubsonicApi& api_;
    MixEngine& engine_;
    ContinuousPlay& continuous_;
    std::function<Config()> config_;
    Taste& taste_;
    PlayerOptions options_;

    PlayerState state_;
    bool paused_ = false;
    std::map<std::string, std::string> urlToId_;
    std::unique_ptr<Mpv> mpv_;
    OutputHold reservation_;
    bool hadPlayback_ = false;
    /// The entry that failed (or that mpv moved on to after it) until mpv is idle or the user acts; its events
    /// are dropped so it never shows as playing.
    std::optional<std::int64_t> failedEntry_;
    /// Counts user actions, so a stop queued after a failure never undoes one made meanwhile.
    int userActions_ = 0;
    /// After the queue is replaced or a jump: events of the old song are dropped until the new one starts.
    bool awaitingStart_ = false;

    std::optional<EqProfile> eqProfile_;
    bool eqAuto_ = false;
    int eqRate_ = 48'000;
    bool eqInstalled_ = false;
    std::map<std::pair<std::string, std::string>, std::string> eqSent_;

    bool submitted_ = false;
    bool announced_ = false;
    int generation_ = 0;
    /// Which mix is current; a mix job's results are dropped once another one replaced it.
    int mixId_ = 0;
    bool mixActive_ = false;
    std::stop_source mixStop_;
    std::stop_source topUpStop_;
    /// mpv playlist entry ids, parallel to the queue; the current song is the entry mpv last started.
    std::vector<std::int64_t> entries_;
    std::optional<std::int64_t> currentEntry_;

    // Declared last so they stop (and join) before anything above is destroyed.
    Executor mixExec_;
    Executor topUpExec_;
    Executor scrobbleExec_;
    Executor probeExec_;
};

}  // namespace apollo::services
