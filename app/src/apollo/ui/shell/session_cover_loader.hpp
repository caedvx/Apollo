// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <memory>

#include "apollo/ui/art/cover_loader.hpp"

namespace apollo {
class SubsonicApi;
}
namespace apollo::services {
class HiResArt;
}

namespace apollo::ui {

class ServerCoverLoader;

/// The one CoverLoader the app hands out. Screens keep a reference to it from the start, but covers only exist once
/// a session does: attach() builds the real ServerCoverLoader then, detach() drops it before the session goes.
class SessionCoverLoader : public CoverLoader {
    Q_OBJECT

public:
    explicit SessionCoverLoader(QObject* parent = nullptr);
    ~SessionCoverLoader() override;

    void attach(SubsonicApi& api, services::HiResArt* hiRes, const std::filesystem::path& diskDir);
    void detach();

    QImage get(const QString& coverArt, int sizePx) override;
    void describe(const QString& coverArt, const QString& album, const QString& artist) override;

private:
    std::unique_ptr<ServerCoverLoader> inner_;
};

}  // namespace apollo::ui
