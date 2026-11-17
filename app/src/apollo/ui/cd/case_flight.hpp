// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointer>
#include <QQuickItem>
#include <QRectF>
#include <QTimer>
#include <optional>

#include "apollo/model/models.hpp"

namespace apollo::ui {

class GlassPrefs;
class Spring;
class Tween;
struct UiContext;

namespace cd {

class DiscSpin;
class JewelCase;

/// The flight's path, kept apart from the item so it can be tested on its own.
namespace flight {
/// The lid starts opening once the flight is this far along, so landing and opening are one motion.
inline constexpr double LID_FROM = 0.6;
/// An album page that never reports its case (slow load, failure) doesn't strand the flight.
inline constexpr int GIVE_UP_MS = 1500;
/// The flying case is laid out open throughout: shut, it sits in the right half, so the box starting at the shelf
/// slot `from` reaches one case-width further left.
QRectF startRect(const QRectF& from);
QRectF lerp(const QRectF& a, const QRectF& b, double t);
/// Where the flying case's box is at `progress` (0 on the shelf, 1 on the page).
QRectF at(const QRectF& from, const QRectF& to, double progress);
}  // namespace flight

/// A case flying between its shelf slot and the album page's open case (port of CaseFlight). One overlay for
/// the whole window, above the pages: give it the window's size; it takes no input. The shelf and the page each
/// hide their own copy while it is in the air (hidesOnShelf / hidesOnPage, re-checked on changed()).
///
/// Opening: the shelf calls launch(album, slot) and opens the album page; the page reports its case box with
/// setTarget() whenever it lays out (the flight starts with the first one) and hands over its case and spin with
/// attachPage(). The case flies there on the settle spring, its lid swinging open (expo-out, SCENE) from 60 % of
/// the way; on landing the page's case takes the lid exactly where it is, so the swap shows nothing.
/// Back: the shell calls returnFrom(id) when leaving that album for Home; the case closes while already flying back
/// to the slot it came from. cancel() drops the flight (the shelf moved, the user went elsewhere).
class CaseFlight : public QQuickItem {
    Q_OBJECT

public:
    explicit CaseFlight(UiContext& ui, QQuickItem* parent = nullptr);

    /// Takes off from `fromScene`, the case's slot on the shelf (ShelfCamera::bounds, in scene coordinates). Does
    /// nothing with reduce motion on: the page simply opens.
    void launch(const Album& album, const QRectF& fromScene);
    /// The album page's case box (JewelCase::sceneBox of its fitOpen case). Ignored for other albums.
    void setTarget(const QString& albumId, const QRectF& toScene);
    /// The page's own case and spin: the flying disc turns with it, and the lid is handed over both ways.
    void attachPage(const QString& albumId, JewelCase* pageCase, DiscSpin* pageSpin);
    /// Flies back to the shelf if this album's flight is known; otherwise there's nothing to show.
    void returnFrom(const QString& albumId);
    /// Drops any flight: the place it was flying to or from is gone.
    void cancel();
    /// Hidden while Now Playing covers the pages; the flight still runs.
    void setShown(bool shown);

    bool active() const { return active_; }
    bool opening() const { return opening_; }
    bool landed() const { return landed_; }
    const Album& album() const { return album_; }
    bool hidesOnPage(const QString& albumId) const;
    bool hidesOnShelf(const QString& albumId) const;
    double progress() const;
    double lid() const { return lid_; }
    JewelCase* flyingCase() const { return case_; }
    /// "p:0.42 lid:0.10", as the the old app overlay describes itself to tests.
    QString describe() const;

signals:
    /// active(), opening() or landed() changed.
    void changed();

private:
    void startOpening();
    void startReturn();
    void setLid(double v);
    void place();
    void maybeDone();
    void land();
    void stopMotion();

    GlassPrefs& prefs_;
    JewelCase* case_;
    Spring* progress_;
    Tween* lidTween_;
    Spring* lidSpring_;
    QTimer giveUp_;

    Album album_;
    std::optional<QRectF> from_;
    std::optional<QRectF> to_;
    bool opening_ = true;
    bool active_ = false;
    bool landed_ = false;
    bool running_ = false;
    bool lidStarted_ = false;
    double lid_ = 0;
    QPointer<JewelCase> page_;
};

}  // namespace cd
}  // namespace apollo::ui
