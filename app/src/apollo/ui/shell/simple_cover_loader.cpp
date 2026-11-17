// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/shell/simple_cover_loader.hpp"

#include <QByteArray>
#include <QMetaObject>

#include "apollo/services/net/http.hpp"

namespace apollo::ui {

SimpleCoverLoader::SimpleCoverLoader(QObject* parent) : CoverLoader(parent) {}

void SimpleCoverLoader::setSource(UrlFor url) {
    url_ = std::move(url);
    images_.clear();
    pending_.clear();
}

int SimpleCoverLoader::bucket(int sizePx) {
    for (int size : {128, 300, 600, 1200}) {
        if (sizePx <= size) return size;
    }
    return 1200;
}

QImage SimpleCoverLoader::get(const QString& coverArt, int sizePx) {
    if (coverArt.isEmpty() || !url_) return {};
    const int size = bucket(sizePx);
    const QString key = coverArt + QLatin1Char('@') + QString::number(size);
    if (auto it = images_.constFind(key); it != images_.constEnd()) return *it;
    if (pending_.contains(key)) return {};
    pending_.insert(key);
    work_.post([this, url = url_, id = coverArt.toStdString(), size, key, coverArt] {
        QImage image;
        try {
            services::HttpClient http;
            services::HttpReply reply = http.get(url(id, size));
            if (reply.status == 200) {
                image.loadFromData(QByteArray::fromStdString(reply.body));
            }
        } catch (const std::exception&) {
            // Network trouble: leave it null; the next get() tries again.
        }
        // Queued to this object: dropped if the loader is gone, run on the UI thread otherwise.
        QMetaObject::invokeMethod(
            this,
            [this, key, coverArt, image] {
                pending_.remove(key);
                if (image.isNull()) return;
                images_.insert(key, image);
                emit loaded(coverArt);
            },
            Qt::QueuedConnection);
    });
    return {};
}

}  // namespace apollo::ui
