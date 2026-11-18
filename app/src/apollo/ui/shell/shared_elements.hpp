// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QElapsedTimer>
#include <QPointer>
#include <QQuickItem>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <memory>
#include <vector>

namespace apollo::ui {

class GlassPrefs;

/// Tags and the flight path, kept apart from the overlay so they can be tested on their own.
namespace shared {
/// The picture of a flying element reaches this share of its box past each edge: a turned case overhangs its box a
/// little, and a lid standing up toward the camera mid-swing reaches about a quarter of the case's height past it.
inline constexpr double BLEED = 0.3;

/// Marks `item` as the element `key` of its screen ("disc-<artistId>", "case-<albumId>", "np-case", "np-disc").
/// A recycled delegate tags itself again on every bind; an empty key untags.
void tag(QQuickItem* item, const QString& key);
QString keyOf(const QQuickItem* item);

struct Tagged {
    QString key;
    QQuickItem* item;
};
/// Every tagged item under `root` (or `root` itself) that is shown, in drawing order. Hidden subtrees are skipped.
std::vector<Tagged> find(QQuickItem* root);

/// The flying box at `progress`: 0 is `a`, 1 is `b`.
QRectF between(const QRectF& a, const QRectF& b, double progress);
}  // namespace shared

/// Elements that carry across a screen change (port of Shared Modifier.shared over AppShell's
/// SharedTransitionLayout): an artist's disc into their page, an album's case into its page, the player bar's case
/// and disc into Now Playing, and back. One overlay for the whole window, above everything; give it the window's
/// size. It takes no input.
///
/// Screens mark their elements with shared::tag. When the shell changes screen it calls carry(from, to): each
/// element tagged under `from` waits, as long as the screen transition lasts, for an element with the same key to
/// show under `to`. Then the arriving element is drawn here (one live picture, ItemLayer) at a box that moves from
/// the leaving element's box to the arriving one's on the settle spring, following the arriving one if it moves.
/// Both originals are hidden until it lands. Going back mid-flight turns the flight round where it is, keeping its
/// speed. With reduce motion on nothing flies: the screens simply crossfade.
class SharedElements : public QQuickItem {
    Q_OBJECT

public:
    explicit SharedElements(GlassPrefs& prefs, QQuickItem* parent = nullptr);
    ~SharedElements() override;

    void carry(QQuickItem* from, QQuickItem* to);
    /// Drops every flight and waiting element at once (rail switches slide whole screens).
    void cancel();
    /// Looks for arrivals and places every flight. Runs every frame while anything waits or flies; public so tests
    /// can run it without a window.
    void step();

    bool waiting() const { return !waiting_.empty(); }
    bool flying(const QString& key) const;
    /// Keys in the air, in drawing order.
    QStringList keys() const;
    /// Where `key` is drawn now, in this item's coordinates; empty when it isn't flying.
    QRectF box(const QString& key) const;
    /// The item `key` is flying to; null when it isn't flying.
    QQuickItem* arriving(const QString& key) const;

private:
    /// An element of the screen that is leaving, until its twin shows up or the transition is over.
    struct Waiting {
        QString key;
        QPointer<QQuickItem> item;
        QRectF scene;
    };
    struct Flight;

    void followFrames(QQuickWindow* window);
    void start(const Waiting& leaving, QQuickItem* arriving);
    void place(Flight& flight);
    void land(Flight* flight);
    Flight* flightFor(const QString& key) const;

    GlassPrefs& prefs_;
    std::vector<Waiting> waiting_;
    QPointer<QQuickItem> to_;
    QElapsedTimer since_;
    std::vector<std::unique_ptr<Flight>> flights_;
    QMetaObject::Connection frames_;
    bool stepping_ = false;
};

}  // namespace apollo::ui
