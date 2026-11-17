// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/cd/case_flight.hpp"

#include <cmath>

#include "apollo/ui/anim/spring.hpp"
#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/cd/disc.hpp"
#include "apollo/ui/cd/jewel_case.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/theme/glass_prefs.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui::cd {

QRectF flight::startRect(const QRectF& from) {
    return QRectF(QPointF(from.left() - from.width(), from.top()), from.bottomRight());
}

QRectF flight::lerp(const QRectF& a, const QRectF& b, double t) {
    auto mix = [t](QPointF p, QPointF q) { return p + (q - p) * t; };
    return QRectF(mix(a.topLeft(), b.topLeft()), mix(a.bottomRight(), b.bottomRight()));
}

QRectF flight::at(const QRectF& from, const QRectF& to, double progress) { return lerp(startRect(from), to, progress); }

CaseFlight::CaseFlight(UiContext& ui, QQuickItem* parent) : QQuickItem(parent), prefs_(ui.glass) {
    case_ = new JewelCase(ui, this);
    case_->setFitOpen(true);
    case_->setTrayDisc(true);
    case_->setVisible(false);

    progress_ = new Spring(0, springs::SETTLE, [this](double v) {
        if (opening_ && running_ && !lidStarted_ && v >= flight::LID_FROM) {
            lidStarted_ = true;
            lidTween_->to(1, motion::SCENE);
        }
        place();
    }, this);
    lidTween_ = new Tween(0, [this](double v) { setLid(v); }, this);
    lidSpring_ = new Spring(0, springs::SETTLE, [this](double v) { setLid(v); }, this);
    // A spring reports that it has settled by stopping.
    connect(progress_, &QAbstractAnimation::stateChanged, this, &CaseFlight::maybeDone);
    connect(lidSpring_, &QAbstractAnimation::stateChanged, this, &CaseFlight::maybeDone);

    giveUp_.setSingleShot(true);
    connect(&giveUp_, &QTimer::timeout, this, [this] {
        if (active_ && !to_) land();
    });
}

void CaseFlight::launch(const Album& album, const QRectF& fromScene) {
    if (prefs_.reduceMotion()) {
        cancel();
        return;
    }
    stopMotion();
    album_ = album;
    from_ = fromScene;
    to_.reset();
    opening_ = true;
    active_ = true;
    landed_ = false;
    page_ = nullptr;
    case_->setAlbum(album);
    case_->setDiscSpin(nullptr);
    progress_->jump(0);
    setLid(0);
    giveUp_.start(flight::GIVE_UP_MS);
    place();
    emit changed();
}

void CaseFlight::setTarget(const QString& albumId, const QRectF& toScene) {
    if (!opening_ || QString::fromStdString(album_.id) != albumId) return;
    to_ = toScene;
    if (active_ && !running_) startOpening();
    place();
}

void CaseFlight::attachPage(const QString& albumId, JewelCase* pageCase, DiscSpin* pageSpin) {
    if (QString::fromStdString(album_.id) != albumId) return;
    page_ = pageCase;
    case_->setDiscSpin(pageSpin);
}

void CaseFlight::returnFrom(const QString& albumId) {
    if (QString::fromStdString(album_.id) == albumId && from_ && to_) {
        opening_ = false;
        active_ = true;
        startReturn();
    } else {
        stopMotion();
        active_ = false;
    }
    place();
    emit changed();
}

void CaseFlight::cancel() {
    stopMotion();
    active_ = false;
    to_.reset();
    place();
    emit changed();
}

void CaseFlight::setShown(bool shown) { case_->setOpacity(shown ? 1 : 0); }

bool CaseFlight::hidesOnPage(const QString& albumId) const {
    return active_ && opening_ && QString::fromStdString(album_.id) == albumId;
}

bool CaseFlight::hidesOnShelf(const QString& albumId) const {
    return active_ && !opening_ && QString::fromStdString(album_.id) == albumId;
}

double CaseFlight::progress() const { return progress_->value(); }

QString CaseFlight::describe() const {
    auto two = [](double v) { return QString::number(std::round(v * 100) / 100); };
    return QStringLiteral("p:%1 lid:%2").arg(two(progress()), two(lid_));
}

void CaseFlight::startOpening() {
    running_ = true;
    lidStarted_ = false;
    lidTween_->jump(0);
    progress_->jump(0);
    progress_->to(1);
}

void CaseFlight::startReturn() {
    running_ = true;
    giveUp_.stop();
    // From wherever the lid and the case are right now, closing while already moving.
    const double from = landed_ && page_ ? page_->lidOpen() : lid_;
    lidTween_->jump(from);
    lidSpring_->jump(from);
    lidSpring_->to(0);
    progress_->to(0);
}

void CaseFlight::setLid(double v) {
    lid_ = v;
    case_->setLidOpen(v);
    maybeDone();
}

void CaseFlight::place() {
    const bool flying = active_ && from_ && to_;
    case_->setVisible(flying);
    if (!flying) return;
    const QRectF box = mapRectFromScene(flight::at(*from_, *to_, progress_->value()));
    case_->setPosition(box.topLeft());
    case_->setSize(box.size());
}

void CaseFlight::maybeDone() {
    if (!running_) return;
    const bool still = progress_->state() != QAbstractAnimation::Running;
    if (opening_) {
        if (still && progress_->value() == 1 && lidStarted_ && lidTween_->value() == 1) {
            // Hand over: the page's case takes the lid exactly where the flying one has it.
            if (page_) page_->setLidOpen(lid_);
            land();
        }
    } else if (still && progress_->value() == 0 && lidSpring_->state() != QAbstractAnimation::Running &&
               lidSpring_->value() == 0) {
        land();
    }
}

void CaseFlight::land() {
    giveUp_.stop();
    running_ = false;
    if (opening_) landed_ = true;
    active_ = false;
    place();
    emit changed();
}

void CaseFlight::stopMotion() {
    running_ = false;
    giveUp_.stop();
    progress_->jump(progress_->value());
    lidTween_->jump(lid_);
    lidSpring_->jump(lid_);
}

}  // namespace apollo::ui::cd
