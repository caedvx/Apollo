// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/cd/jewel_case.hpp"

#include <QQuickWindow>
#include <QStringList>

#include "apollo/ui/anim/spring.hpp"
#include "apollo/ui/cd/case_drawing.hpp"
#include "apollo/ui/cd/cover_source.hpp"
#include "apollo/ui/cd/disc.hpp"
#include "apollo/ui/context.hpp"

namespace apollo::ui::cd {

QString spineLabel(const Album& album) {
    QStringList parts;
    if (album.artist) parts << QString::fromStdString(*album.artist);
    parts << QString::fromStdString(album.name);
    return parts.join(QStringLiteral("  ·  ")).toUpper();
}

// --- JewelCase ---

JewelCase::JewelCase(UiContext& ui, QQuickItem* parent) : QQuickItem(parent), covers_(new CoverSource(ui.covers, this)) {
    setFlag(ItemHasContents);
    connect(covers_, &CoverSource::ready, this, &JewelCase::refreshCover);
    lidSpring_ = new Spring(0, springs::SETTLE, [this](double v) {
        lid_ = v;
        emit lidChanged(v);
        update();
    }, this);
}

void JewelCase::setAlbum(const Album& album) {
    setCover(album.coverArt ? QString::fromStdString(*album.coverArt) : QString());
    setSpineLabel(spineLabel(album));
}

void JewelCase::setCover(const QString& coverArt) {
    if (coverArt == coverArt_) return;
    coverArt_ = coverArt;
    refreshCover();
}

void JewelCase::refreshCover() {
    image_ = covers_->get(coverArt_);
    update();
}

void JewelCase::setSpineLabel(const QString& label) {
    spine_ = label;
    update();
}

void JewelCase::setYaw(double degrees) {
    yaw_ = degrees;
    update();
}

void JewelCase::setLidOpen(double open) { lidSpring_->jump(open); }

void JewelCase::lidTo(double target) { lidSpring_->to(target); }

void JewelCase::setFitOpen(bool fitOpen) {
    fitOpen_ = fitOpen;
    update();
}

void JewelCase::setSpine(Spine spine) {
    spineMode_ = spine;
    update();
}

void JewelCase::setTrayDisc(bool shown) {
    trayDisc_ = shown;
    update();
}

void JewelCase::setDiscSpin(DiscSpin* spin) {
    disconnect(turning_);
    spin_ = spin;
    // Spinning only redraws; the nodes stay.
    if (spin) turning_ = connect(spin, &DiscSpin::turned, this, [this] { if (trayDisc_ && lid_ > 0) update(); });
    update();
}

double JewelCase::discAngle() const { return spin_ ? spin_->angle() : 0; }

bool JewelCase::spineShown() const {
    switch (spineMode_) {
    case Spine::Auto: return yaw_ != 0 || fitOpen_;
    case Spine::Shown: return true;
    case Spine::Hidden: return false;
    }
    return false;
}

ShelfCamera JewelCase::camera() const {
    return ShelfCamera(QPointF(width() / 2, height() / 2), fitUnit(size(), fitOpen_));
}

CasePose JewelCase::pose() const {
    // Open, the pair (lid + tray) is centred rather than the tray alone.
    const float shift = fitOpen_ ? CASE_W * fitUnit(size(), true) / 2 : 0;
    return CasePose::single(static_cast<float>(yaw_), static_cast<float>(lid_), shift);
}

bool JewelCase::hits(QPointF local) const { return width() > 0 && height() > 0 && camera().hits(local, pose()); }

QRectF JewelCase::sceneBox() const { return mapRectToScene(QRectF(0, 0, width(), height())); }

void JewelCase::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.size() != previous.size()) update();
}

QSGNode* JewelCase::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    if (width() <= 0 || height() <= 0) {
        delete old;
        return nullptr;
    }
    auto* root = old ? static_cast<CaseRoot*>(old) : new CaseRoot;
    root->begin();
    CaseDrawing& drawing = root->drawing(QStringLiteral("case"));
    drawing.setCover(window(), image_);
    drawing.syncBody(window(), camera(), pose(), spineShown() ? spine_ : QString(), TrayDisc{trayDisc_, discAngle()});
    root->addBody(drawing);
    root->finish();
    return root;
}

// --- CaseStage ---

CaseStage::CaseStage(UiContext& ui, QQuickItem* parent)
    : QQuickItem(parent), covers_(new CoverSource(ui.covers, this)), camera_(QPointF(), 1) {
    setFlag(ItemHasContents);
    connect(covers_, &CoverSource::ready, this, &CaseStage::refreshCovers);
}

void CaseStage::setCamera(const ShelfCamera& camera) {
    camera_ = camera;
    update();
}

void CaseStage::setCases(std::vector<StageCase> cases) {
    cases_ = std::move(cases);
    refreshCovers();
}

void CaseStage::refreshCovers() {
    QHash<QString, QImage> kept;
    for (const StageCase& c : cases_) {
        if (kept.contains(c.coverArt)) continue;
        const QImage known = images_.value(c.coverArt);
        kept.insert(c.coverArt, known.isNull() ? covers_->get(c.coverArt) : known);
    }
    images_ = std::move(kept);
    update();
}

void CaseStage::setFloor(bool floor) {
    floor_ = floor;
    update();
}

void CaseStage::setEdgeFade(double edge) {
    edgeFade_ = edge;
    update();
}

int CaseStage::caseAt(QPointF local) const {
    for (int i = static_cast<int>(cases_.size()) - 1; i >= 0; --i) {
        if (camera_.hits(local, cases_[static_cast<size_t>(i)].pose)) return i;
    }
    return -1;
}

QSGNode* CaseStage::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    if (cases_.empty()) {
        delete old;
        return nullptr;
    }
    auto* root = old ? static_cast<CaseRoot*>(old) : new CaseRoot;
    root->begin();
    std::vector<CaseDrawing*> drawings;
    for (const StageCase& c : cases_) {
        CaseDrawing& d = root->drawing(c.key);
        d.setCover(window(), images_.value(c.coverArt));
        d.setStageFade(static_cast<float>(width()), static_cast<float>(edgeFade_));
        drawings.push_back(&d);
    }
    if (floor_) {
        for (size_t i = 0; i < cases_.size(); ++i) {
            if (drawings[i]->syncReflection(camera_, cases_[i].pose)) root->addReflection(*drawings[i]);
        }
        for (size_t i = 0; i < cases_.size(); ++i) {
            drawings[i]->syncShadow(camera_, cases_[i].pose);
            root->addShadow(*drawings[i]);
        }
    }
    for (size_t i = 0; i < cases_.size(); ++i) {
        if (cases_[i].hidden) continue;
        drawings[i]->syncBody(window(), camera_, cases_[i].pose, cases_[i].spine, {});
        root->addBody(*drawings[i]);
    }
    root->finish();
    return root;
}

}  // namespace apollo::ui::cd
