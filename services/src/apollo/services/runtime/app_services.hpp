// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "apollo/mix/continuous_play.hpp"
#include "apollo/mix/mix_engine.hpp"
#include "apollo/services/art/hi_res_art.hpp"
#include "apollo/services/artists/artist_identity.hpp"
#include "apollo/services/config/config.hpp"
#include "apollo/services/config/keyring.hpp"
#include "apollo/services/config/paths.hpp"
#include "apollo/services/eq/eq_controller.hpp"
#include "apollo/services/eq/eq_store.hpp"
#include "apollo/services/eq/output_watcher.hpp"
#include "apollo/services/exec/executor.hpp"
#include "apollo/services/lyrics/lyrics_service.hpp"
#include "apollo/services/mpris/mpris.hpp"
#include "apollo/services/output/alsa_devices.hpp"
#include "apollo/services/output/output_args.hpp"
#include "apollo/services/output/pipewire_check.hpp"
#include "apollo/services/player/player_controller.hpp"
#include "apollo/services/subsonic/subsonic_client.hpp"
#include "apollo/services/sync/brainz_sync.hpp"
#include "apollo/services/taste/taste_service.hpp"

namespace apollo::services {

/// What the login screen shows for a failed connection.
std::string loginErrorMessage(const std::exception& error, const std::string& serverUrl);

/// Holds the exclusive ALSA device through the ReserveDevice1 protocol; empty when output is shared.
/// Throws std::runtime_error with a user-facing message when the device is missing or busy.
OutputHold reserveExclusive(const Config& config);

/// Everything that exists once the app is logged in, built together and torn down in reverse.
struct Session {
    std::unique_ptr<SubsonicClient> api;
    std::unique_ptr<TasteService> taste;
    std::unique_ptr<MixEngine> engine;
    std::unique_ptr<ContinuousPlay> continuous;
    std::unique_ptr<PlayerController> player;
    std::unique_ptr<OutputWatcher> outputs;
    std::unique_ptr<EqStore> eqStore;
    std::unique_ptr<EqController> eq;
    std::unique_ptr<Mpris> mpris;
    std::unique_ptr<HiResArt> art;
    std::unique_ptr<LyricsService> lyrics;
    std::unique_ptr<ArtistIdentity> artists;
    std::shared_ptr<BrainzSync> brainz;
    /// Background jobs that use the services above; declared last so it stops and joins first.
    std::unique_ptr<Executor> work;
};

/// What tests swap out so they never touch the real keyring, the MPRIS name of a running player, the audio
/// hardware, the old app's files or the real MusicBrainz and ListenBrainz.
struct AppOptions {
    Keyring keyring = Keyring();
    std::string mprisSuffix = "apollo";
    /// Where the old app keeps its files; nullopt means legacyDirs().
    std::optional<DataDirs> legacy;
    std::string musicBrainzUrl = "https://musicbrainz.org/ws/2";
    std::string listenBrainzUrl = "https://api.listenbrainz.org/1";
    /// Where ArtistIdentity looks artist names up.
    std::string artistSearchUrl = "https://musicbrainz.org/ws/2/artist/";
    std::function<OutputHold(const Config&)> reserveOutput = reserveExclusive;
    /// Appended to mpv's arguments, after the output ones (tests pass "--ao=null").
    std::vector<std::string> extraMpvArgs;
    std::function<std::vector<AlsaDevice>()> listDevices = alsa_devices::list;
    std::function<std::vector<std::string>()> pipewireWarnings = pipewire_check::current;
};

/// The rating-sync part of Settings (the old app BrainzSettings).
struct BrainzState {
    /// Set when a MusicBrainz user is configured and its password is in the keyring.
    std::optional<std::string> musicBrainzUser;
    bool musicBrainzOn = true;
    /// A ListenBrainz token is in the keyring.
    bool listenBrainzConnected = false;
    bool listenBrainzOn = true;
    /// The last connect or sync result, or the sync's progress while it runs.
    std::optional<std::string> status;
    bool busy = false;
    bool operator==(const BrainzState&) const = default;
};

/// The composition root: config, login, and the services of a logged-in session. Lives on the UI thread; blocking
/// work (keyring, ping, artist refresh) runs on its own executor and reports back with signals.
class AppServices : public QObject {
    Q_OBJECT

public:
    explicit AppServices(DataDirs dirs = currentDirs(), AppOptions options = {}, QObject* parent = nullptr);
    ~AppServices() override;

    const DataDirs& dirs() const { return dirs_; }
    /// A copy, safe from any thread.
    Config config() const;
    /// Saves at once and applies it: an output change restarts the player's output, and configChanged() tells
    /// the UI (glass, shell layout). Volume changes go through the player and are saved 500 ms after the last one.
    void setConfig(const Config& config);

    /// Logs in with the password saved in the keyring, if there is one; emits connected or loginFailed.
    void connectSaved();
    /// Logs in and, on success, saves the password and the server/user to config.
    void login(const std::string& serverUrl, const std::string& user, const std::string& password);

    /// Null until connected.
    Session* session() { return session_.get(); }

    /// Ends the session (aboutToEndSession first, so the UI can let go of it), then signedOut(). The password
    /// stays in the keyring, as in the old app. Don't call it from inside an item the UI is about to delete.
    void signOut();

    // Output, for Settings: the ALSA interfaces and, in shared mode, what stops playback being bit-perfect.
    const std::vector<AlsaDevice>& outputDevices() const { return outputDevices_; }
    const std::vector<std::string>& outputWarnings() const { return outputWarnings_; }
    /// Lists them again on a worker; outputInfoChanged() when done.
    void refreshOutputInfo();

    // MusicBrainz ratings and ListenBrainz loves. Keyring and network work runs on workers; brainzChanged()
    // reports every change of brainzState().
    BrainzState brainzState() const;
    void connectMusicBrainz(const std::string& user, const std::string& password);
    void disconnectMusicBrainz();
    void setMusicBrainzOn(bool on);
    void connectListenBrainz(const std::string& token);
    void disconnectListenBrainz();
    void setListenBrainzOn(bool on);
    /// Pushes every rated album and favourite song (BrainzSync::syncAll) on the session's work executor.
    void syncAll();

    /// Copies the old app's settings and caches over ours (importLegacy) on a worker, then reloads the config;
    /// imported() carries the summary line. A live session takes up what was replaced: the output, EQ profiles and
    /// settings, taste scores, the hi-res cover index and the artist aliases.
    void importFromLegacy();
    /// The same, only when this is the first launch (no config.json yet). Call before connectSaved().
    void importOnFirstLaunch();

signals:
    void connected();
    void loginFailed(const QString& message);
    /// No saved password: show the login screen.
    void loginNeeded();
    /// The session is about to be destroyed: drop everything that points into it.
    void aboutToEndSession();
    /// After signOut(): show the login screen.
    void signedOut();
    /// config() changed through setConfig, a sync setting or an import.
    void configChanged();
    void outputInfoChanged();
    void brainzChanged();
    void imported(const QString& summary);

private:
    struct Secrets {
        std::optional<std::string> musicBrainzPassword;
        std::optional<std::string> listenBrainzToken;
    };
    Secrets readSecrets(const Config& config) const;
    void tryConnect(Config config, std::string password, bool save);
    void startSession(std::unique_ptr<SubsonicClient> api, const Secrets& secrets);
    void endSession();
    std::unique_ptr<BrainzSync> makeSync(const Config& config, const Secrets& secrets) const;
    /// Rebuilds the session's BrainzSync from config() and secrets_.
    void rebuildBrainz();
    void setBrainzStatus(std::optional<std::string> status);
    /// Runs on background_: the import, then the reloaded config handed to the UI thread.
    void runImport();
    /// After an import, on the UI thread: the session reads again what the import replaced. `before` is the config
    /// it replaced; `taste` the imported scores, read right after the copy so a save of the old ones can't win.
    void reloadImported(const Config& before, std::optional<TasteSnapshot> taste);
    /// What a config change means for the running output (shared with setConfig).
    void applyOutput(const Config& before, const Config& now);

    void store(const Config& config);

    DataDirs dirs_;
    AppOptions options_;
    mutable std::mutex configMutex_;
    Config config_;
    QTimer volumeSave_;
    Executor background_;
    std::unique_ptr<Session> session_;
    /// Counts sessions, so a worker's answer for a session that has since ended is dropped.
    int generation_ = 0;
    /// What the keyring held for the current session; UI thread only.
    Secrets secrets_;
    std::optional<std::string> brainzStatus_;
    bool brainzBusy_ = false;
    std::vector<AlsaDevice> outputDevices_;
    std::vector<std::string> outputWarnings_;
};

}  // namespace apollo::services
