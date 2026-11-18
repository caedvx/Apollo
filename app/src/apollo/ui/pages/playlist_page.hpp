// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QString>
#include <optional>
#include <string>

#include "apollo/model/models.hpp"
#include "apollo/ui/scene/virtual_grid.hpp"
#include "apollo/ui/shell/pages.hpp"

namespace apollo::ui {

struct PageEnv;
class ClampedText;
class PageNote;
class PillButton;
class Text;
class Tween;

namespace cd {
class JewelCase;
}

/// One playlist laid out like an album spread (CollectionPages PlaylistPage): the playlist as a jewel case, its
/// name, song count and length with Play, Shuffle, Rename and Delete hold the left; its songs are glass tiles in a grid
/// on the right. A tile plays the playlist from there; its menu also moves it up or down or takes it out. Edits show
/// at once and are saved after.
class PlaylistPage : public Page {
    Q_OBJECT

public:
    PlaylistPage(PageEnv& env, const QString& id, QQuickItem* parent = nullptr);

    bool pageKey(int key) override;

    // For tests.
    const std::optional<PlaylistWithSongs>& playlist() const { return playlist_; }
    VirtualGrid* list() const { return list_; }
    cd::JewelCase* jewelCase() const { return case_; }
    PillButton* playButton() const { return play_; }
    PillButton* shuffleButton() const { return shuffle_; }
    PillButton* renameButton() const { return rename_; }
    PillButton* deleteButton() const { return delete_; }
    QString note() const;

    // The edits (CollectionPages PlaylistPage), public so tests and the debug driver can drive them.
    /// Moves the song at `from` to `to`; nothing when `to` is outside the list.
    void move(int from, int to);
    void remove(int index);
    void rename(const QString& name);
    /// Asks first, then deletes and goes back.
    void confirmDelete();

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void load();
    void show(const PlaylistWithSongs& playlist);
    void playingChanged();
    void showSongs();
    void place();

    PageEnv& env_;
    QString id_;
    std::optional<PlaylistWithSongs> playlist_;
    std::string playing_;

    QQuickItem* content_;
    QQuickItem* side_;
    cd::JewelCase* case_;
    ClampedText* name_;
    Text* facts_;
    PillButton* play_;
    PillButton* shuffle_;
    PillButton* rename_;
    PillButton* delete_;
    VirtualGrid* list_;
    PageNote* note_;
    Tween* reveal_ = nullptr;
};

}  // namespace apollo::ui
