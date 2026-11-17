// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QHash>
#include <QImage>
#include <QSet>
#include <QString>
#include <functional>
#include <optional>
#include <string>

#include "apollo/services/exec/executor.hpp"
#include "apollo/ui/art/cover_loader.hpp"

namespace apollo::ui {

/// Minimal cover loader for the app until ServerCoverLoader lands: fetches `url(coverArt, sizePx)` with the services
/// HttpClient on two workers, decodes there, and keeps every decoded image in memory. No disk cache, no hi-res art.
class SimpleCoverLoader : public CoverLoader {
    Q_OBJECT

public:
    /// Builds the URL for a cover at a size; called on a worker. Null until set: get() then returns nothing.
    using UrlFor = std::function<std::string(const std::string& coverArt, int sizePx)>;

    explicit SimpleCoverLoader(QObject* parent = nullptr);
    void setSource(UrlFor url);

    QImage get(const QString& coverArt, int sizePx) override;

private:
    /// Server art comes in a few sizes so nearby requests share one download.
    static int bucket(int sizePx);

    UrlFor url_;
    QHash<QString, QImage> images_;
    QSet<QString> pending_;
    // Last, so its threads stop before what their jobs touch goes away.
    services::Executor work_{2};
};

}  // namespace apollo::ui
