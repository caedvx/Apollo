// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <optional>
#include <string>
#include <vector>

#include "apollo/ui/player/now_playing_layout.hpp"
#include "apollo/ui/shell/shell_layout.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"

namespace apollo::ui {

struct PageEnv;

struct OutputDevice {
    QString id;
    QString label;
    bool operator==(const OutputDevice&) const = default;
};

/// What the Settings page shows and edits (SettingsScreen SettingsState).
struct SettingsState {
    QString serverUrl;
    QString user;
    bool exclusive = true;
    std::vector<OutputDevice> devices;
    QString device;
    bool continuousPlay = true;
    bool randomFallback = true;
    QStringList warnings;
    GlassStyle glass = GlassStyle::Balanced;
    bool reduceMotion = false;
    ShellLayout shell = ShellLayout::TopBar;
    NowPlayingLayout nowPlaying = NowPlayingLayout::Card;
    bool operator==(const SettingsState&) const = default;
};

/// MusicBrainz ratings and ListenBrainz loves (SettingsScreen BrainzSettings).
struct BrainzSettings {
    /// Set when connected: a user with its password in the keyring.
    std::optional<QString> musicBrainzUser;
    bool musicBrainzOn = true;
    bool listenBrainzConnected = false;
    bool listenBrainzOn = true;
    std::optional<QString> status;
    bool busy = false;
    bool operator==(const BrainzSettings&) const = default;
};

/// The "Import from the old app" row: the last result line, and whether an import is running.
struct ImportState {
    std::optional<QString> status;
    bool busy = false;
    bool operator==(const ImportState&) const = default;
};

/// Everything the Settings page reads and does, behind one interface so the page can be tested with a fake. The
/// app's version is ServicesSettings. changed() means "read the state again".
class SettingsSource : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    /// The source the app hangs on the shell (see ServicesSettings), or null without one (demos, tests).
    static SettingsSource* find(const PageEnv& env);

    virtual SettingsState state() const = 0;
    /// The page sends the whole state back with one thing changed, as SettingsScreen's onChange.
    virtual void change(const SettingsState& next) = 0;
    /// Lists the interfaces and checks PipeWire again; the page asks each time it opens.
    virtual void refreshOutput() = 0;
    virtual void signOut() = 0;

    virtual BrainzSettings brainz() const = 0;
    virtual void connectMusicBrainz(const QString& user, const QString& password) = 0;
    virtual void disconnectMusicBrainz() = 0;
    virtual void setMusicBrainzOn(bool on) = 0;
    virtual void connectListenBrainz(const QString& token) = 0;
    virtual void disconnectListenBrainz() = 0;
    virtual void setListenBrainzOn(bool on) = 0;
    virtual void syncAll() = 0;

    virtual ImportState importState() const = 0;
    virtual void importFromLegacy() = 0;

signals:
    void changed();
};

}  // namespace apollo::ui
