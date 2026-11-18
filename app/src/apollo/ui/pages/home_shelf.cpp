// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/home_shelf.hpp"

#include "apollo/ui/player/bar_parts.hpp"

#include <QMouseEvent>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/ui/cd/case_flight.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/player/bar_parts.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace home_shelf {

Layout layout(QSizeF box) {
    const double roomH = box.height() - CAPTION_HEIGHT;
    const double unit = std::min({roomH / (cd::CASE_H * STAGE_CASES), box.width() * 0.42 / cd::CASE_W,
                                  MAX_CASE_HEIGHT / cd::CASE_H});
    Layout l;
    l.unit = static_cast<float>(std::max(0.0, unit));
    l.stageHeight = cd::CASE_H * l.unit * STAGE_CASES;
    l.stageTop = (box.height() - l.stageHeight - CAPTION_HEIGHT) / 2;
    l.captionTop = l.stageTop + l.stageHeight;
    return l;
}

double edgeFor(double width) { return std::min(EDGE_FADE, width / 6); }

int roundHalfUp(double v) { return static_cast<int>(std::floor(v + 0.5)); }

int centreOf(double position, int count) { return std::clamp(roundHalfUp(position), 0, std::max(0, count - 1)); }

std::vector<int> drawOrder(double position, int count) {
    std::vector<int> order;
    if (count <= 0) return order;
    const int centre = centreOf(position, count);
    for (int i = std::max(0, centre - WINDOW); i <= std::min(count - 1, centre + WINDOW); ++i) order.push_back(i);
    std::ranges::stable_sort(order, [position](int a, int b) { return std::abs(a - position) > std::abs(b - position); });
    return order;
}

// A straight line fitted through the recent samples (least squares); its slope is the speed.
double velocity(const std::vector<Sample>& samples, qint64 releaseMs) {
    if (samples.empty() || releaseMs - samples.back().ms > VELOCITY_STOPPED_MS) return 0;
    const qint64 newest = samples.back().ms;
    double n = 0, st = 0, sx = 0, stt = 0, stx = 0;
    for (const Sample& s : samples) {
        if (newest - s.ms > VELOCITY_HORIZON_MS) continue;
        const double t = static_cast<double>(s.ms - newest) / 1000;
        n += 1;
        st += t;
        sx += s.x;
        stt += t * t;
        stx += t * s.x;
    }
    const double spread = n * stt - st * st;
    if (n < 2 || spread <= 0) return 0;
    return (n * stx - st * sx) / spread;
}

double flingTarget(double target, double velocity, double dragUnit) {
    return roundHalfUp(target - velocity / dragUnit * 0.16);
}

}  // namespace home_shelf

namespace {

QString qs(const std::optional<std::string>& s) { return s ? QString::fromStdString(*s) : QString(); }

/// "Artist · 1999", leaving out what isn't known.
QString detailLine(const Album& album) {
    QStringList parts;
    if (album.artist) parts << QString::fromStdString(*album.artist);
    if (album.year) parts << QString::number(*album.year);
    return parts.join(QStringLiteral(" · "));
}

// The caption's Play pill, heart and stars sit 10 px apart, 12 px under the text; the heart is 38 px.
constexpr double BUTTON_GAP = 10;
constexpr double BUTTONS_TOP = 12;
constexpr double HEART_SIZE = 38;

}  // namespace

HomeShelf::HomeShelf(PageEnv& env, QQuickItem* parent) : QQuickItem(parent), env_(env) {
    setClip(true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);

    stage_ = new cd::CaseStage(env_.ui, this);
    stage_->setClip(true);

    caption_ = new QQuickItem(this);
    title_ = new Text(QString(), type::title(), colors::OnBg, caption_);
    detail_ = new Text(QString(), type::detail(), colors::OnBgMuted, caption_);
    play_ = new PillButton(env_.ui, QStringLiteral("Play"), true, QStringLiteral("play_arrow"), caption_);
    heart_ = new IconButton(env_.ui, QStringLiteral("favorite_border"), QStringLiteral("Add to favourites"), caption_,
                            HEART_SIZE, HEART_SIZE * 0.55);
    // Favourite and rate the album facing you without opening it (CdShelf).
    stars_ = new player::RatingStars(caption_);
    connect(play_, &Pressable::clicked, this, [this] {
        if (centre_ >= 0) ui::playAlbum(env_, albums_[static_cast<size_t>(centre_)].id);
    });
    connect(heart_, &Pressable::clicked, this, [this] {
        if (centre_ < 0) return;
        const Album& album = albums_[static_cast<size_t>(centre_)];
        env_.library.setStarred(StarTargets{.albumIds = {album.id}}, !env_.library.isStarred(album.id, album.starred));
        restyleHeart();
    });
    connect(stars_, &player::RatingStars::rated, this, [this](int rating) {
        if (centre_ < 0) return;
        env_.library.rateAlbum(albums_[static_cast<size_t>(centre_)].id, rating);
        restyleHeart();
    });
    connect(&env_.library, &LibraryData::marksChanged, this, [this](const QString& id) {
        if (centre_ >= 0 && id.toStdString() == albums_[static_cast<size_t>(centre_)].id) restyleHeart();
    });

    glide_ = new Spring(0, home_shelf::GLIDE, [this](double v) { moved(v); }, this);
    wheelSettle_.setSingleShot(true);
    connect(&wheelSettle_, &QTimer::timeout, this, [this] { goTo(home_shelf::roundHalfUp(target_)); });

    // A case flying home stays off the shelf until it lands.
    if (env_.flight) connect(env_.flight, &cd::CaseFlight::changed, this, &HomeShelf::placeCases);
}

void HomeShelf::setAlbums(std::vector<Album> albums) {
    albums_ = std::move(albums);
    const double last = std::max(0.0, static_cast<double>(albums_.size()) - 1);
    target_ = std::clamp(target_, 0.0, last);
    if (glide_->value() > last) glide_->jump(last);
    centre_ = -1;
    moved(glide_->value());
}

void HomeShelf::jumpTo(int index) {
    target_ = std::clamp(static_cast<double>(index), 0.0, std::max(0.0, static_cast<double>(albums_.size()) - 1));
    glide_->jump(target_);
}

void HomeShelf::goTo(double t) {
    endReturn();
    target_ = std::clamp(t, 0.0, std::max(0.0, static_cast<double>(albums_.size()) - 1));
    glide_->to(target_);
}

void HomeShelf::step(int n) { goTo(home_shelf::roundHalfUp(target_) + n); }

void HomeShelf::scroll(double delta) {
    if (delta == 0) return;
    wheelSettle_.stop();
    if (std::abs(delta) >= 1) {
        step(home_shelf::roundHalfUp(delta));
    } else {
        goTo(target_ + delta * 0.6);
        wheelSettle_.start(home_shelf::WHEEL_SETTLE_MS);
    }
}

void HomeShelf::click(QPointF local) {
    const int i = caseAt(local);
    if (i < 0) return;
    if (i == centre_) openCentre();
    else goTo(i);
}

void HomeShelf::openCentre() {
    if (albums_.empty()) return;
    const Album album = albums_[static_cast<size_t>(home_shelf::centreOf(position(), static_cast<int>(albums_.size())))];
    if (env_.flight && stage_->width() > 0 && stage_->height() > 0) env_.flight->launch(album, centreSlot());
    env_.open(Dest{Dest::Kind::Album, QString::fromStdString(album.id)});
}

bool HomeShelf::key(int key) {
    switch (key) {
    case Qt::Key_Left: step(-1); return true;
    case Qt::Key_Right: step(1); return true;
    case Qt::Key_Return:
    case Qt::Key_Enter: openCentre(); return true;
    default: return false;
    }
}

int HomeShelf::caseAt(QPointF local) const {
    if (albums_.empty() || layout_.unit <= 0) return -1;
    const QPointF p = mapToItem(stage_, local);
    if (!stage_->contains(p)) return -1;
    const cd::ShelfCamera cam = camera();
    std::vector<int> nearest = home_shelf::drawOrder(position(), static_cast<int>(albums_.size()));
    std::ranges::reverse(nearest);
    for (int i : nearest) {
        if (cam.hits(p, cd::CasePose::shelf(static_cast<float>(i - position()), layout_.unit))) return i;
    }
    return -1;
}

QRectF HomeShelf::centreSlot() const {
    const int i = home_shelf::centreOf(position(), static_cast<int>(albums_.size()));
    const QRectF slot = camera().bounds(cd::CasePose::shelf(static_cast<float>(i - position()), layout_.unit));
    return stage_->mapRectToScene(slot);
}

QString HomeShelf::describe() const {
    return QStringLiteral("centre:%1 pos:%2 cases:%3")
        .arg(centre_)
        .arg(position(), 0, 'f', 2)
        .arg(stage_->cases().size());
}

cd::StageCase HomeShelf::stageCase(int index, float unit) const {
    const Album& album = albums_[static_cast<size_t>(index)];
    const QString key = QString::fromStdString(album.id);
    return cd::StageCase{.key = key,
                         .coverArt = qs(album.coverArt),
                         .spine = cd::spineLabel(album),
                         .pose = cd::CasePose::shelf(static_cast<float>(index - position()), unit),
                         .hidden = env_.flight && env_.flight->hidesOnShelf(key)};
}

cd::ShelfCamera HomeShelf::camera() const { return cd::ShelfCamera::forStage(stage_->width(), layout_.unit); }

void HomeShelf::moved(double position) {
    placeCases();
    const int centre = albums_.empty() ? -1 : home_shelf::centreOf(position, static_cast<int>(albums_.size()));
    if (centre == centre_) return;
    centre_ = centre;
    showCentre();
    if (centre_ >= 0) emit centreChanged(centre_);
}

void HomeShelf::placeCases() {
    std::vector<cd::StageCase> cases;
    if (layout_.unit > 0) {
        for (int i : home_shelf::drawOrder(position(), static_cast<int>(albums_.size()))) {
            cases.push_back(stageCase(i, layout_.unit));
        }
    }
    stage_->setCases(std::move(cases));
}

void HomeShelf::showCentre() {
    caption_->setVisible(centre_ >= 0);
    if (centre_ < 0) return;
    const Album& album = albums_[static_cast<size_t>(centre_)];
    title_->setText(QString::fromStdString(album.name));
    detail_->setText(detailLine(album));
    restyleHeart();
    polish();
}

void HomeShelf::restyleHeart() {
    if (centre_ < 0) return;
    const Album& album = albums_[static_cast<size_t>(centre_)];
    const bool starred = env_.library.isStarred(album.id, album.starred);
    heart_->setIcon(starred ? QStringLiteral("favorite") : QStringLiteral("favorite_border"));
    heart_->setTint(starred ? colors::OnBg : colors::OnBgMuted);
    stars_->setRating(env_.library.ratingOf(album.id, album.userRating));
}

void HomeShelf::endReturn() {
    if (env_.flight && env_.flight->active() && !env_.flight->opening()) env_.flight->cancel();
}

void HomeShelf::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.size() != previous.size()) polish();
}

void HomeShelf::relayout() { updatePolish(); }

void HomeShelf::updatePolish() {
    const double w = width();
    layout_ = home_shelf::layout(size());
    stage_->setPosition(QPointF(0, layout_.stageTop));
    stage_->setSize(QSizeF(w, layout_.stageHeight));
    stage_->setCamera(camera());
    stage_->setEdgeFade(home_shelf::edgeFor(w));
    placeCases();

    // The caption: centred lines no wider than 520 px, then Play, the heart and the stars on one centre line.
    const double maxW = std::min(home_shelf::CAPTION_MAX_WIDTH, w);
    caption_->setPosition(QPointF(0, layout_.captionTop));
    caption_->setSize(QSizeF(w, home_shelf::CAPTION_HEIGHT));
    double y = 0;
    for (Text* line : {title_, detail_}) {
        line->setWidth(std::min(line->implicitWidth(), maxW));
        line->setPosition(QPointF(std::round((w - line->width()) / 2), y));
        y += line->implicitHeight();
    }
    y += BUTTONS_TOP;
    const QSizeF playSize(play_->implicitWidth(), play_->implicitHeight());
    const double rowH = std::max(playSize.height(), HEART_SIZE);
    const QSizeF starsSize(stars_->implicitWidth(), stars_->implicitHeight());
    const double rowW = playSize.width() + BUTTON_GAP + HEART_SIZE + BUTTON_GAP + starsSize.width();
    const double left = std::round((w - rowW) / 2);
    play_->setSize(playSize);
    play_->setPosition(QPointF(left, y + std::round((rowH - playSize.height()) / 2)));
    heart_->setPosition(QPointF(left + playSize.width() + BUTTON_GAP, y + std::round((rowH - HEART_SIZE) / 2)));
    stars_->setSize(starsSize);
    stars_->setPosition(QPointF(left + playSize.width() + BUTTON_GAP + HEART_SIZE + BUTTON_GAP,
                                y + std::round((rowH - starsSize.height()) / 2)));
}

void HomeShelf::mousePressEvent(QMouseEvent* event) {
    const QPointF p = event->position();
    if (!stage_->contains(mapToItem(stage_, p))) {
        event->ignore();
        return;
    }
    if (event->button() == Qt::RightButton) {
        const int i = caseAt(p);
        if (i < 0) {
            event->ignore();
            return;
        }
        const Album& album = albums_[static_cast<size_t>(i)];
        ContextMenu::open(env_.ui, this, event->scenePosition(), menus::forAlbum(env_, album));
        event->accept();
        return;
    }
    if (event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    pressed_ = true;
    dragging_ = false;
    pressAt_ = p;
    event->accept();
}

void HomeShelf::mouseMoveEvent(QMouseEvent* event) {
    if (!pressed_) return;
    const double x = event->position().x();
    if (!dragging_) {
        const double dx = x - pressAt_.x();
        if (std::abs(dx) <= home_shelf::TOUCH_SLOP) return;
        // A drag from here; the slop itself doesn't move the shelf.
        dragging_ = true;
        wheelSettle_.stop();
        samples_.clear();
        lastX_ = pressAt_.x() + std::copysign(home_shelf::TOUCH_SLOP, dx);
        setKeepMouseGrab(true);
    }
    samples_.push_back({static_cast<qint64>(event->timestamp()), x});
    const double dragUnit = cd::CASE_W * layout_.unit * 0.3;
    if (dragUnit > 0) {
        target_ = std::clamp(target_ - (x - lastX_) / dragUnit, 0.0, std::max(0.0, static_cast<double>(albums_.size()) - 1));
        endReturn();
        glide_->jump(target_);
    }
    lastX_ = x;
}

void HomeShelf::mouseReleaseEvent(QMouseEvent* event) {
    if (!pressed_) return;
    pressed_ = false;
    setKeepMouseGrab(false);
    if (dragging_) {
        dragging_ = false;
        const double v = home_shelf::velocity(samples_, static_cast<qint64>(event->timestamp()));
        goTo(home_shelf::flingTarget(target_, v, cd::CASE_W * layout_.unit * 0.3));
    } else {
        click(event->position());
    }
}

void HomeShelf::mouseUngrabEvent() {
    if (!pressed_) return;
    pressed_ = false;
    setKeepMouseGrab(false);
    if (dragging_) {
        dragging_ = false;
        goTo(home_shelf::roundHalfUp(target_));
    }
}

void HomeShelf::wheelEvent(QWheelEvent* event) {
    if (!stage_->contains(mapToItem(stage_, event->position()))) {
        event->ignore();
        return;
    }
    // the old UI toolkit counts notches towards the user (and to the right) as positive; Qt's angleDelta is the other way.
    const double dx = -event->angleDelta().x() / 120.0;
    const double dy = -event->angleDelta().y() / 120.0;
    const double delta = std::abs(dx) > std::abs(dy) ? dx : dy;
    if (delta == 0) {
        event->ignore();
        return;
    }
    event->accept();
    scroll(delta);
}

}  // namespace apollo::ui
