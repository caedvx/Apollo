// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/art/server_cover_loader.hpp"

#include <QCoreApplication>
#include <QDebug>

#include <fstream>
#include <iterator>
#include <system_error>

#include "apollo/api/subsonic_api.hpp"
#include "apollo/error.hpp"
#include "apollo/services/art/hi_res_art.hpp"

namespace apollo::ui {

namespace {

std::optional<std::string> readFile(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), {});
}

/// Writes next to the target and renames, so a reader never sees half a file.
void writeFile(const std::filesystem::path& file, const std::string& bytes) {
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    std::filesystem::path partial = file;
    partial += ".part";
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        if (!out) return;
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (!out) return;
    }
    std::filesystem::rename(partial, file, error);
}

QImage decode(const std::string& bytes, int sizePx) {
    QImage image;
    if (!image.loadFromData(reinterpret_cast<const uchar*>(bytes.data()), static_cast<qsizetype>(bytes.size()))) return {};
    // A hi-res file or a server that ignores `size` can hand back far more than asked for; keep memory in check.
    if (std::max(image.width(), image.height()) > sizePx * 5 / 4) {
        image = image.scaled(sizePx, sizePx, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return image;
}

}  // namespace

bool isSafeCoverName(const QString& coverArt) {
    if (coverArt.isEmpty() || coverArt.contains(QStringLiteral(".."))) return false;
    for (QChar c : coverArt) {
        const bool ok = (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z') || (c >= u'0' && c <= u'9') || c == u'_' ||
                        c == u'.' || c == u'-';
        if (!ok) return false;
    }
    return true;
}

ServerCoverLoader::ServerCoverLoader(SubsonicApi& api, services::HiResArt* hiRes, std::filesystem::path diskDir,
                                     Fetch fetch, QObject* parent)
    : CoverLoader(parent), api_(api), hiRes_(hiRes), diskDir_(std::move(diskDir)), fetch_(std::move(fetch)) {
    if (!fetch_) {
        fetch_ = [this](const std::string& url) -> std::optional<std::string> {
            try {
                services::HttpReply reply = http_.get(url);
                if (reply.status >= 200 && reply.status < 300) return std::move(reply.body);
            } catch (const ApiError&) {
            }
            return std::nullopt;
        };
    }
    if (hiRes_) connect(hiRes_, &services::HiResArt::versionChanged, this, &ServerCoverLoader::recheckHiRes);
}

ServerCoverLoader::~ServerCoverLoader() { worker_.stop(); }

QImage ServerCoverLoader::get(const QString& coverArt, int sizePx) {
    if (coverArt.isEmpty() || sizePx <= 0) return {};
    const Key key{coverArt, sizePx};
    auto hit = index_.find(key);
    if (hit == index_.end()) {
        // A bigger copy already in memory does as well.
        for (auto it = lru_.begin(); it != lru_.end(); ++it) {
            if (it->key.cover == coverArt && it->key.size > sizePx) {
                hit = index_.find(it->key);
                break;
            }
        }
    }
    if (hit != index_.end()) {
        lru_.splice(lru_.begin(), lru_, *hit);
        return (*hit)->image;
    }
    if (auto failed = failed_.find(key); failed != failed_.end()) {
        if (std::chrono::steady_clock::now() - *failed < RETRY_AFTER) return {};
        failed_.erase(failed);
    }
    start(key);
    return {};
}

void ServerCoverLoader::start(const Key& key) {
    if (loading_.contains(key)) return;
    loading_.insert(key);
    const std::string url = api_.coverArtUrl(key.cover.toStdString(), key.size);
    worker_.post([this, key, url] {
        Result result = load(key, url, false);
        QMetaObject::invokeMethod(this, [this, key, result] { finish(key, result); }, Qt::QueuedConnection);
    });
}

ServerCoverLoader::Result ServerCoverLoader::load(const Key& key, const std::string& serverUrl, bool hiResOnly) {
    const std::string cover = key.cover.toStdString();
    if (hiRes_ && key.size >= HI_RES_FROM_PX) {
        // Only ask for a decided cover: model() on an undecided one would start a lookup without an album.
        std::optional<std::string> status = hiRes_->status(cover);
        if (status && *status != "none") {
            if (std::optional<std::string> url = hiRes_->model(cover, {}, std::nullopt); url && url->starts_with("file://")) {
                if (std::optional<std::string> bytes = readFile(url->substr(7))) {
                    QImage image = decode(*bytes, key.size);
                    if (!image.isNull()) return {image, true};
                }
            }
        }
    }

    if (hiResOnly) return {};

    std::filesystem::path file;
    if (!diskDir_.empty() && isSafeCoverName(key.cover)) {
        file = diskDir_ / (cover + "@" + std::to_string(key.size));
        if (std::optional<std::string> bytes = readFile(file)) {
            QImage image = decode(*bytes, key.size);
            if (!image.isNull()) return {image, false};
            std::error_code error;
            std::filesystem::remove(file, error);
        }
    }

    std::optional<std::string> bytes = fetch_(serverUrl);
    if (!bytes) return {};
    QImage image = decode(*bytes, key.size);
    if (!image.isNull() && !file.empty()) writeFile(file, *bytes);
    return {image, false};
}

void ServerCoverLoader::finish(const Key& key, const Result& result) {
    loading_.remove(key);
    if (result.image.isNull()) {
        if (!index_.contains(key)) failed_.insert(key, std::chrono::steady_clock::now());
        return;
    }
    insert(key, result.image, result.hiRes);
    emit loaded(key.cover);
}

void ServerCoverLoader::insert(const Key& key, const QImage& image, bool hiRes) {
    if (auto old = index_.find(key); old != index_.end()) {
        memoryBytes_ -= (*old)->image.sizeInBytes();
        lru_.erase(*old);
        index_.erase(old);
    }
    lru_.push_front({key, image, hiRes});
    index_.insert(key, lru_.begin());
    memoryBytes_ += image.sizeInBytes();
    trim();
}

void ServerCoverLoader::trim() {
    // Always keep the newest image, even when it alone is over the limit.
    while (memoryBytes_ > memoryLimit_ && lru_.size() > 1) {
        const Entry& last = lru_.back();
        memoryBytes_ -= last.image.sizeInBytes();
        index_.remove(last.key);
        lru_.pop_back();
    }
}

void ServerCoverLoader::setMemoryLimit(qsizetype bytes) {
    memoryLimit_ = bytes;
    trim();
}

void ServerCoverLoader::describe(const QString& coverArt, const QString& album, const QString& artist) {
    if (!hiRes_ || coverArt.isEmpty() || album.isEmpty()) return;
    if (described_.contains(coverArt)) return;
    described_.insert(coverArt);
    std::optional<std::string> by;
    if (!artist.isEmpty()) by = artist.toStdString();
    worker_.post([hiRes = hiRes_, cover = coverArt.toStdString(), album = album.toStdString(), by] {
        hiRes->model(cover, album, by);
    });
}

void ServerCoverLoader::recheckHiRes() {
    // Large covers drawn from the server's art switch to HiResArt's file if one has landed for them.
    for (const Entry& entry : lru_) {
        if (entry.hiRes || entry.key.size < HI_RES_FROM_PX || loading_.contains(entry.key)) continue;
        const Key key = entry.key;
        loading_.insert(key);
        worker_.post([this, key] {
            Result result = load(key, {}, true);
            QMetaObject::invokeMethod(this, [this, key, result] {
                if (result.image.isNull()) loading_.remove(key);  // nothing better: keep what is shown
                else finish(key, result);
            }, Qt::QueuedConnection);
        });
    }
}

void ServerCoverLoader::drain() {
    worker_.drain();
    QCoreApplication::sendPostedEvents(this, QEvent::MetaCall);
}

}  // namespace apollo::ui
