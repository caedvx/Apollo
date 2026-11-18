// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "apollo/ui/settings/settings_source.hpp"

namespace apollo::services {
class AppServices;
}

namespace apollo::ui {

/// The app's SettingsSource: reads and writes AppServices' config and runs its sync and import actions (Main's
/// SettingsState wiring). Glass, shell layout and the rest take effect through AppServices::configChanged, which
/// the app follows. Made a child of the AppShell so SettingsSource::find can reach it.
class ServicesSettings : public SettingsSource {
    Q_OBJECT

public:
    explicit ServicesSettings(services::AppServices& services, QObject* parent = nullptr);

    SettingsState state() const override;
    void change(const SettingsState& next) override;
    void refreshOutput() override;
    void signOut() override;

    BrainzSettings brainz() const override;
    void connectMusicBrainz(const QString& user, const QString& password) override;
    void disconnectMusicBrainz() override;
    void setMusicBrainzOn(bool on) override;
    void connectListenBrainz(const QString& token) override;
    void disconnectListenBrainz() override;
    void setListenBrainzOn(bool on) override;
    void syncAll() override;

    ImportState importState() const override { return import_; }
    void importFromLegacy() override;

private:
    services::AppServices& services_;
    ImportState import_;
};

}  // namespace apollo::ui
