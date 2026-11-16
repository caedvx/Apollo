// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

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
#include "apollo/services/output/output_args.hpp"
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

/// What tests swap out so they never touch the real keyring or the MPRIS name of a running player.
struct AppOptions {
    Keyring keyring = Keyring();
    std::string mprisSuffix = "apollo";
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
    /// Saves at once. Volume changes go through the player and are saved 500 ms after the last one.
    void setConfig(const Config& config);

    /// Logs in with the password saved in the keyring, if there is one; emits connected or loginFailed.
    void connectSaved();
    /// Logs in and, on success, saves the password and the server/user to config.
    void login(const std::string& serverUrl, const std::string& user, const std::string& password);

    /// Null until connected.
    Session* session() { return session_.get(); }

signals:
    void connected();
    void loginFailed(const QString& message);
    /// No saved password: show the login screen.
    void loginNeeded();

private:
    struct Secrets {
        std::optional<std::string> musicBrainzPassword;
        std::optional<std::string> listenBrainzToken;
    };
    Secrets readSecrets(const Config& config) const;
    void tryConnect(Config config, std::string password, bool save);
    void startSession(std::unique_ptr<SubsonicClient> api, const Secrets& secrets);

    void store(const Config& config);

    DataDirs dirs_;
    AppOptions options_;
    mutable std::mutex configMutex_;
    Config config_;
    QTimer volumeSave_;
    Executor background_;
    std::unique_ptr<Session> session_;
};

}  // namespace apollo::services
