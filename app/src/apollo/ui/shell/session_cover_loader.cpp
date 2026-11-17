// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/shell/session_cover_loader.hpp"

#include "apollo/ui/art/server_cover_loader.hpp"

namespace apollo::ui {

SessionCoverLoader::SessionCoverLoader(QObject* parent) : CoverLoader(parent) {}

SessionCoverLoader::~SessionCoverLoader() = default;

void SessionCoverLoader::attach(SubsonicApi& api, services::HiResArt* hiRes, const std::filesystem::path& diskDir) {
    inner_ = std::make_unique<ServerCoverLoader>(api, hiRes, diskDir);
    connect(inner_.get(), &CoverLoader::loaded, this, &CoverLoader::loaded);
}

void SessionCoverLoader::detach() { inner_.reset(); }

QImage SessionCoverLoader::get(const QString& coverArt, int sizePx) {
    return inner_ ? inner_->get(coverArt, sizePx) : QImage();
}

void SessionCoverLoader::describe(const QString& coverArt, const QString& album, const QString& artist) {
    if (inner_) inner_->describe(coverArt, album, artist);
}

}  // namespace apollo::ui
