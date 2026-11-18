// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QStringList>
#include <functional>
#include <vector>

#include "apollo/ui/settings/settings_source.hpp"
#include "apollo/ui/shell/pages.hpp"

namespace apollo::ui {

struct UiContext;
class PageHeader;
class PillButton;
class ScrollView;
class Text;
class TextField;

namespace settings {
class Stack;
class ToggleRow;
class SegmentRow;
class TextLink;
class WrapText;
class FieldRow;
class AccountRow;
class ActionRow;
}  // namespace settings

/// The Settings page (port of SettingsScreen): output, playback, appearance, rating sync, server, the C++ app's
/// import from the old app, and about, in one scrolling column at most 720 px wide. Everything it shows comes
/// from a SettingsSource and is re-read on its changed(); every edit goes back through it.
///
/// Items carry the the old app test tags as object names ("bitPerfect", "device:<id>", "glassStyle", "mbConnect", ...),
/// so tests and the debug driver can find them.
class SettingsPage : public Page {
    Q_OBJECT

public:
    SettingsPage(UiContext& ui, SettingsSource& source, QQuickItem* parent = nullptr);
    ~SettingsPage() override;

    bool pageKey(int key) override;
    ScrollView* scroll() const { return scroll_; }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void buildOutput();
    void buildPlayback();
    void buildAppearance();
    void buildSync();
    void buildServer();
    void buildAbout();

    /// Shows what the source says now.
    void refresh();
    void refreshBrainz();
    /// Sends the current state back with `edit` applied (SettingsScreen's onChange(state.copy(...))).
    void change(const std::function<void(SettingsState&)>& edit);
    void place();

    UiContext& ui_;
    SettingsSource& source_;
    ScrollView* scroll_;
    settings::Stack* column_;

    // Output
    settings::ToggleRow* bitPerfect_;
    Text* interfaceLabel_;
    settings::Stack* devices_;
    std::vector<OutputDevice> shownDevices_;
    settings::Stack* warnings_;
    QStringList shownWarnings_;
    // Playback
    settings::ToggleRow* continuousPlay_;
    settings::ToggleRow* randomFallback_;
    // Appearance
    settings::SegmentRow* shell_;
    settings::SegmentRow* nowPlaying_;
    settings::SegmentRow* glass_;
    settings::ToggleRow* reduceMotion_;
    // Sync
    settings::ToggleRow* mbOn_;
    settings::TextLink* mbDisconnect_;
    Text* mbTitle_;
    settings::WrapText* mbDetail_;
    settings::FieldRow* mbForm_;
    settings::ToggleRow* lbOn_;
    settings::TextLink* lbDisconnect_;
    Text* lbTitle_;
    settings::WrapText* lbDetail_;
    settings::FieldRow* lbForm_;
    PillButton* syncAll_;
    settings::WrapText* brainzStatus_;
    // Server
    settings::AccountRow* account_;
    settings::ActionRow* import_;
    settings::WrapText* importStatus_;
};

}  // namespace apollo::ui
