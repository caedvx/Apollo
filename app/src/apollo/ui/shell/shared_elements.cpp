// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/shell/shared_elements.hpp"

#include <QQuickWindow>
#include <QScopedValueRollback>
#include <algorithm>

#include "apollo/ui/anim/spring.hpp"
#include "apollo/ui/glass/backdrop.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

constexpr const char* KEY_PROPERTY = "apolloSharedKey";

QRectF sceneBox(const QQuickItem* item) { return item->mapRectToScene(QRectF(QPointF(0, 0), item->size())); }

QSizeF larger(QSizeF a, QSizeF b) { return {std::max(a.width(), b.width()), std::max(a.height(), b.height())}; }

void collect(QQuickItem* item, std::vector<shared::Tagged>& found) {
    if (!item->isVisible()) return;
    if (QString key = shared::keyOf(item); !key.isEmpty()) found.push_back({key, item});
    for (QQuickItem* child : item->childItems()) collect(child, found);
}

}  // namespace

void shared::tag(QQuickItem* item, const QString& key) {
    item->setProperty(KEY_PROPERTY, key.isEmpty() ? QVariant() : QVariant(key));
}

QString shared::keyOf(const QQuickItem* item) { return item->property(KEY_PROPERTY).toString(); }

std::vector<shared::Tagged> shared::find(QQuickItem* root) {
    std::vector<Tagged> found;
    if (root) collect(root, found);
    return found;
}

QRectF shared::between(const QRectF& a, const QRectF& b, double progress) {
    auto mix = [progress](QPointF p, QPointF q) { return p + (q - p) * progress; };
    return QRectF(mix(a.topLeft(), b.topLeft()), mix(a.bottomRight(), b.bottomRight()));
}

/// One element in the air. The spring runs from end `a` (0) to end `b` (1), or back; the end it heads for is
/// drawn here, the other one is hidden where it stands.
struct SharedElements::Flight {
    QString key;
    QPointer<QQuickItem> a;
    QPointer<QQuickItem> b;
    QRectF aScene;
    QRectF bScene;
    QRectF box;
    std::unique_ptr<ItemLayer> drawn;
    std::unique_ptr<ItemLayer> hidden;
    Spring* progress = nullptr;

    bool headsForB() const { return progress->target() == 1; }
    QQuickItem* arriving() const { return headsForB() ? b.data() : a.data(); }

    ~Flight() {
        // Landing happens inside the spring's own stop(): let it return before it goes.
        progress->disconnect();
        progress->stop();
        progress->deleteLater();
    }
};

SharedElements::SharedElements(GlassPrefs& prefs, QQuickItem* parent) : QQuickItem(parent), prefs_(prefs) {
    // Made inside a shell that is already on screen, the item has its window before this constructor runs.
    connect(this, &QQuickItem::windowChanged, this, &SharedElements::followFrames);
    followFrames(window());
}

SharedElements::~SharedElements() { disconnect(frames_); }

void SharedElements::carry(QQuickItem* from, QQuickItem* to) {
    waiting_.clear();
    to_ = to;
    if (prefs_.reduceMotion()) {
        cancel();
        return;
    }
    if (!from || !to) return;
    for (const shared::Tagged& tagged : shared::find(from)) {
        waiting_.push_back({tagged.key, tagged.item, sceneBox(tagged.item)});
    }
    since_.start();
    step();
}

void SharedElements::cancel() {
    waiting_.clear();
    flights_.clear();
}

void SharedElements::step() {
    // A spring starting up reports its first value straight away, which lands back here mid-step.
    if (stepping_) return;
    const QScopedValueRollback guard(stepping_, true);
    if (!waiting_.empty()) {
        // As long as the screens take to change (AppShell's fade-through): later arrivals simply fade in.
        const int window = motion::ms(motion::FADE_IN_DELAY + motion::FADE_IN_AFTER);
        if (!to_ || since_.elapsed() > window) {
            waiting_.clear();
        } else {
            const std::vector<shared::Tagged> shown = shared::find(to_);
            std::erase_if(waiting_, [&](const Waiting& leaving) {
                const auto twin = std::ranges::find_if(shown, [&](const shared::Tagged& t) {
                    return t.key == leaving.key && t.item != leaving.item && !t.item->size().isEmpty();
                });
                if (twin == shown.end()) return false;
                start(leaving, twin->item);
                return true;
            });
        }
    }
    // A flight whose destination closed (its page went) has nowhere to land.
    std::erase_if(flights_, [](const std::unique_ptr<Flight>& f) { return f->arriving() == nullptr; });
    for (const std::unique_ptr<Flight>& flight : flights_) place(*flight);
}

void SharedElements::start(const Waiting& leaving, QQuickItem* arriving) {
    if (Flight* flight = flightFor(leaving.key)) {
        // Already in the air: turn round where it is. The end it was heading for is the one it now leaves, from
        // where that end stands now.
        const bool wasToB = flight->headsForB();
        if (wasToB) {
            if (flight->b) flight->bScene = sceneBox(flight->b);
            flight->a = arriving;
            flight->aScene = sceneBox(arriving);
        } else {
            if (flight->a) flight->aScene = sceneBox(flight->a);
            flight->b = arriving;
            flight->bScene = sceneBox(arriving);
        }
        flight->drawn->setSource(arriving);
        flight->hidden->setSource(leaving.item);
        flight->drawn->setLargest(larger(flight->aScene.size(), flight->bScene.size()));
        flight->progress->to(wasToB ? 0 : 1);
        place(*flight);
        return;
    }

    auto flight = std::make_unique<Flight>();
    flight->key = leaving.key;
    flight->a = leaving.item;
    flight->aScene = leaving.scene;
    flight->b = arriving;
    flight->bScene = sceneBox(arriving);
    flight->drawn = std::make_unique<ItemLayer>(arriving, this);
    flight->drawn->setBleed(shared::BLEED);
    flight->drawn->setLargest(larger(flight->aScene.size(), flight->bScene.size()));
    flight->hidden = std::make_unique<ItemLayer>(leaving.item, this, false);
    flight->progress = new Spring(0, springs::SETTLE, [this](double) { step(); }, this);
    Flight* raw = flight.get();
    // A spring reports that it has settled by stopping.
    connect(raw->progress, &QAbstractAnimation::stateChanged, this, [this, raw] {
        if (raw->progress->state() != QAbstractAnimation::Running && raw->progress->value() == raw->progress->target()) {
            land(raw);
        }
    });
    flights_.push_back(std::move(flight));
    raw->progress->to(1);
    place(*raw);
}

void SharedElements::place(Flight& flight) {
    // The arriving end is followed (a page still laying out, the player bar sliding back); the leaving one stays
    // where it was when the flight left it.
    if (QQuickItem* to = flight.arriving()) (flight.headsForB() ? flight.bScene : flight.aScene) = sceneBox(to);
    flight.box = mapRectFromScene(shared::between(flight.aScene, flight.bScene, flight.progress->value()));
    flight.drawn->place(flight.box);
}

void SharedElements::land(Flight* flight) {
    std::erase_if(flights_, [flight](const std::unique_ptr<Flight>& f) { return f.get() == flight; });
}

SharedElements::Flight* SharedElements::flightFor(const QString& key) const {
    const auto it = std::ranges::find(flights_, key, &Flight::key);
    return it == flights_.end() ? nullptr : it->get();
}

bool SharedElements::flying(const QString& key) const { return flightFor(key) != nullptr; }

QStringList SharedElements::keys() const {
    QStringList keys;
    for (const std::unique_ptr<Flight>& flight : flights_) keys << flight->key;
    return keys;
}

QRectF SharedElements::box(const QString& key) const {
    const Flight* flight = flightFor(key);
    return flight ? flight->box : QRectF();
}

QQuickItem* SharedElements::arriving(const QString& key) const {
    const Flight* flight = flightFor(key);
    return flight ? flight->arriving() : nullptr;
}

void SharedElements::followFrames(QQuickWindow* window) {
    disconnect(frames_);
    // After the frame's animations and layout, before it is drawn: boxes are where this frame shows them.
    if (window) {
        frames_ = connect(window, &QQuickWindow::afterAnimating, this, [this] {
            if (!waiting_.empty() || !flights_.empty()) step();
        });
    }
}

}  // namespace apollo::ui
