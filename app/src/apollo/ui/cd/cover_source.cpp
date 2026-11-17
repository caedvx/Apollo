// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/cd/cover_source.hpp"

#include "apollo/ui/art/cover_loader.hpp"

namespace apollo::ui::cd {

CoverSource::CoverSource(CoverLoader& loader, QObject* parent) : QObject(parent), loader_(loader) {
    connect(&loader_, &CoverLoader::loaded, this, [this](const QString& coverArt) {
        if (waiting_.remove(coverArt)) emit ready();
    });
}

QImage CoverSource::get(const QString& coverArt) {
    if (coverArt.isEmpty()) return {};
    QImage image = loader_.get(coverArt, SIZE);
    if (image.isNull()) waiting_.insert(coverArt);
    return image;
}

}  // namespace apollo::ui::cd
