// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QColor>
#include <QFont>
#include <QQuickItem>
#include <QString>
#include <optional>
#include <string>
#include <vector>

#include "apollo/model/models.hpp"
#include "apollo/ui/library/widgets.hpp"

namespace apollo::ui {

class Glass;
class HoverBackground;
class Icon;
class IconButton;
class RoundedRect;
class Text;
struct UiContext;

namespace player {
class RatingStars;
}

// The pieces of the Album page's booklet spread (Pages AlbumPage and TrackTile).

/// Text over up to `maxLines` lines, the last cut short with "…" (the old UI toolkit Text maxLines). Set its width; its
/// implicit height is the number of lines it needs times the line height.
class ClampedText : public QQuickItem {
    Q_OBJECT

public:
    /// `lineHeight` 0 uses the font's own.
    ClampedText(const QFont& font, const QColor& color, int maxLines, double lineHeight = 0, QQuickItem* parent = nullptr);

    void setText(const QString& text);
    const QString& text() const { return text_; }
    void setFont(const QFont& font);
    /// The lines as shown at the current width.
    QStringList lines() const;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();
    double lineHeight() const;

    QString text_;
    QFont font_;
    QColor color_;
    int maxLines_;
    double lineHeight_;
    std::vector<Text*> lines_;
};

/// A track on its album's page (Pages TrackTile): a glass card 72 px tall with 20 px corners, the track number
/// in big muted figures, the title (two lines at most) over the time (and the artist, when it isn't the album's),
/// stars beside the time and a heart at the end, each on hover or when set. The playing track is lit, with a bold
/// title and a mark for its number. clicked() plays it; right click asks for the song menu.
class TrackTile : public ContextPressable {
    Q_OBJECT

public:
    static constexpr double HEIGHT = 72;

    explicit TrackTile(UiContext& ui, QQuickItem* parent = nullptr);

    void setSong(const Song& song, const std::optional<std::string>& albumArtist);
    const Song& song() const { return song_; }
    void setPlaying(bool playing);
    bool playing() const { return playing_; }
    void setStarred(bool starred);
    bool starred() const { return starred_; }
    void setRating(int rating);
    int rating() const { return rating_; }

    ClampedText* title() const { return title_; }
    Text* detail() const { return detail_; }
    IconButton* heart() const { return heart_; }
    player::RatingStars* stars() const { return stars_; }

signals:
    /// The heart was clicked; `starred` is the new state (already shown).
    void starToggled(bool starred);
    /// A star was clicked; `rating` is the new rating (already shown).
    void rated(int rating);

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void layout();
    void restyle();

    Song song_;
    bool playing_ = false;
    bool starred_ = false;
    int rating_ = 0;
    Glass* glass_;
    RoundedRect* highlight_;
    HoverBackground* hover_;
    Text* number_;
    Icon* playingMark_;
    ClampedText* title_;
    Text* detail_;
    player::RatingStars* stars_;
    IconButton* heart_;
};

}  // namespace apollo::ui
