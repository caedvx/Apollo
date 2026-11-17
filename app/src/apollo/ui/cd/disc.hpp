// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QImage>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QString>

namespace apollo::ui {

class Tween;
struct UiContext;

namespace cd {

class CoverSource;

/// A disc's rotation in degrees, always moving forward (port of Disc rememberDiscSpin). It spins at one turn
/// per 2.2 s while playing, eases to a stop over 900 ms (expo-out) when paused and spins back up on play. An idle
/// spin asks for no frames. One spin can drive several discs (the album page's tray and its lifting copy).
class DiscSpin : public QObject {
    Q_OBJECT

public:
    static constexpr double SECONDS_PER_TURN = 2.2;
    static constexpr int EASE_MS = 900;

    /// Starts already at full speed when `playing`, as a disc first shown mid-song does.
    explicit DiscSpin(QObject* parent = nullptr, bool playing = false);
    ~DiscSpin() override;

    void setPlaying(bool playing);
    bool playing() const { return playing_; }
    /// 0 (still) to 1 (full speed).
    double speed() const;
    double angle() const { return angle_; }
    /// Moves on by `seconds` at the current speed. The frame clock calls it; tests call it directly.
    void advance(double seconds);

signals:
    void turned(double angle);

private:
    class Clock;
    Clock* clock_;
    Tween* speed_;
    bool playing_ = false;
    double turns_ = 0;  // degrees turned so far
    double angle_ = 0;
};

/// A printed CD seen from above, filling the largest centred square (port of Disc): silver, the cover on the
/// label turning with the disc, the print ("ALBUM", bold, under the hub) turning with it, a clear hub ring and a
/// sheen that stays fixed to the light. The hole in the middle is see-through.
///
///     auto* disc = new cd::Disc(ui, parent);
///     disc->setCover(coverArt);
///     disc->setPrint(album.name);   // printed only when the disc is at least 80 px wide
///     disc->setPlaying(playing);    // or setSpin(page->spin()) to turn with another disc, setSpins(false) for never
class Disc : public QQuickItem {
    Q_OBJECT

public:
    explicit Disc(UiContext& ui, QQuickItem* parent = nullptr);

    void setCover(const QString& coverArt);
    const QString& cover() const { return coverArt_; }
    void setPrint(const QString& print);
    /// Plays or pauses this disc's own spin.
    void setPlaying(bool playing);
    /// False: never turns and keeps no spin at all (artist tiles; grids hold dozens).
    void setSpins(bool spins);
    /// Turns with `shared` instead of its own spin; nullptr goes back to its own.
    void setSpin(DiscSpin* shared);
    DiscSpin* spin() const { return spin_; }
    /// Disc's stateDescription: turning ("spinning") or not ("still").
    bool spinning() const;
    double angle() const;

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    void follow(DiscSpin* spin);
    void refreshCover();

    CoverSource* covers_;
    QString coverArt_;
    QImage image_;
    QString print_;
    bool spins_ = true;
    DiscSpin* own_ = nullptr;
    QPointer<DiscSpin> spin_;
    QMetaObject::Connection turning_;
};

}  // namespace cd
}  // namespace apollo::ui
