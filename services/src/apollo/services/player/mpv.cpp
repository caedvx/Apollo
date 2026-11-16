// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/player/mpv.hpp"

#include <mpv/client.h>

#include <QPointer>
#include <QVariantList>
#include <QVariantMap>
#include <clocale>
#include <cstring>
#include <mutex>

namespace apollo::services {

struct Mpv::Waker {
    std::mutex mutex;
    Mpv* target = nullptr;
};

namespace {

QVariant toVariant(const mpv_node& node) {
    switch (node.format) {
        case MPV_FORMAT_STRING:
            return QString::fromUtf8(node.u.string);
        case MPV_FORMAT_FLAG:
            return node.u.flag != 0;
        case MPV_FORMAT_INT64:
            return static_cast<qlonglong>(node.u.int64);
        case MPV_FORMAT_DOUBLE:
            return node.u.double_;
        case MPV_FORMAT_NODE_ARRAY: {
            QVariantList list;
            for (int i = 0; i < node.u.list->num; ++i) list.push_back(toVariant(node.u.list->values[i]));
            return list;
        }
        case MPV_FORMAT_NODE_MAP: {
            QVariantMap map;
            for (int i = 0; i < node.u.list->num; ++i)
                map.insert(QString::fromUtf8(node.u.list->keys[i]), toVariant(node.u.list->values[i]));
            return map;
        }
        default:
            return {};
    }
}

/// "--name=value" -> {name, value}; "--no-name" -> {name, "no"}; "--name" -> {name, "yes"}.
std::pair<std::string, std::string> splitOption(const std::string& arg) {
    std::string body = arg.starts_with("--") ? arg.substr(2) : arg;
    if (auto eq = body.find('='); eq != std::string::npos) return {body.substr(0, eq), body.substr(eq + 1)};
    if (body.starts_with("no-")) return {body.substr(3), "no"};
    return {body, "yes"};
}

/// libmpv parses numbers with the C library, so it refuses to start unless LC_NUMERIC is "C". The locale is
/// process-wide and not thread-safe to change, so main() sets it once before any thread starts; here we only check.
mpv_handle* createHandle() {
    const char* numeric = std::setlocale(LC_NUMERIC, nullptr);
    if (numeric == nullptr || std::strcmp(numeric, "C") != 0) {
        throw MpvError(std::string("mpv needs LC_NUMERIC=C but it is ") + (numeric ? numeric : "unset") +
                       "; call std::setlocale(LC_NUMERIC, \"C\") in main() after creating the Qt application");
    }
    mpv_handle* handle = mpv_create();
    if (handle == nullptr) throw MpvError("mpv could not be created");
    return handle;
}

}  // namespace

Mpv::Mpv(const std::vector<std::string>& args, QObject* parent)
    : QObject(parent), handle_(createHandle()), waker_(std::make_unique<Waker>()) {
    try {
        for (const auto& arg : args) {
            auto [name, value] = splitOption(arg);
            check(mpv_set_option_string(handle_, name.c_str(), value.c_str()), "option " + arg);
        }
        check(mpv_initialize(handle_), "mpv start");
    } catch (...) {
        mpv_terminate_destroy(handle_);
        throw;
    }
    waker_->target = this;
    mpv_set_wakeup_callback(handle_, &Mpv::wakeup, waker_.get());
}

Mpv::~Mpv() {
    {
        // After this no wakeup can post to us; drains already queued are dropped with the QObject.
        std::lock_guard lock(waker_->mutex);
        waker_->target = nullptr;
    }
    mpv_terminate_destroy(handle_);
}

void Mpv::wakeup(void* data) {
    auto* waker = static_cast<Waker*>(data);
    std::lock_guard lock(waker->mutex);
    Mpv* self = waker->target;
    if (self == nullptr || self->drainQueued_.exchange(true)) return;
    QMetaObject::invokeMethod(self, &Mpv::drain, Qt::QueuedConnection);
}

void Mpv::drain() {
    drainQueued_ = false;
    QPointer<Mpv> guard(this);
    while (guard) {
        mpv_event* e = mpv_wait_event(handle_, 0);
        if (e->event_id == MPV_EVENT_NONE) return;
        MpvEvent out;
        out.name = mpv_event_name(e->event_id);
        switch (e->event_id) {
            case MPV_EVENT_START_FILE:
                out.entryId = static_cast<mpv_event_start_file*>(e->data)->playlist_entry_id;
                break;
            case MPV_EVENT_END_FILE: {
                auto* end = static_cast<mpv_event_end_file*>(e->data);
                out.entryId = end->playlist_entry_id;
                switch (end->reason) {
                    case MPV_END_FILE_REASON_EOF: out.reason = "eof"; break;
                    case MPV_END_FILE_REASON_STOP: out.reason = "stop"; break;
                    case MPV_END_FILE_REASON_QUIT: out.reason = "quit"; break;
                    case MPV_END_FILE_REASON_ERROR: out.reason = "error"; break;
                    case MPV_END_FILE_REASON_REDIRECT: out.reason = "redirect"; break;
                }
                if (end->reason == MPV_END_FILE_REASON_ERROR) out.fileError = mpv_error_string(end->error);
                break;
            }
            case MPV_EVENT_PROPERTY_CHANGE: {
                auto* prop = static_cast<mpv_event_property*>(e->data);
                out.property = prop->name;
                if (prop->format == MPV_FORMAT_NODE && prop->data != nullptr)
                    out.data = toVariant(*static_cast<mpv_node*>(prop->data));
                break;
            }
            case MPV_EVENT_SHUTDOWN:
                alive_ = false;
                break;
            default:
                break;
        }
        emit event(out);
    }
}

void Mpv::check(int status, const std::string& what) const {
    if (status < 0) throw MpvError(what + ": " + mpv_error_string(status));
}

QVariant Mpv::command(const std::vector<std::string>& args) {
    std::vector<const char*> argv;
    for (const auto& a : args) argv.push_back(a.c_str());
    argv.push_back(nullptr);
    mpv_node result{};
    check(mpv_command_ret(handle_, argv.data(), &result), args.empty() ? "command" : args.front());
    QVariant out = toVariant(result);
    mpv_free_node_contents(&result);
    return out;
}

void Mpv::setProperty(const std::string& name, const std::string& value) {
    check(mpv_set_property_string(handle_, name.c_str(), value.c_str()), "set " + name);
}

QVariant Mpv::getProperty(const std::string& name) {
    mpv_node node{};
    check(mpv_get_property(handle_, name.c_str(), MPV_FORMAT_NODE, &node), "get " + name);
    QVariant out = toVariant(node);
    mpv_free_node_contents(&node);
    return out;
}

void Mpv::observe(std::uint64_t id, const std::string& name) {
    check(mpv_observe_property(handle_, id, name.c_str(), MPV_FORMAT_NODE), "observe " + name);
}

}  // namespace apollo::services
