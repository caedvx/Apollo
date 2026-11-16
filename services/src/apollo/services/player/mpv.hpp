// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>
#include <QVariant>
#include <atomic>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

struct mpv_handle;

namespace apollo::services {

class MpvError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// One libmpv event as plain data. `name` is mpv's own event name ("start-file", "end-file", "property-change",
/// "shutdown", ...); the other fields are filled for the events that carry them.
struct MpvEvent {
    std::string name;
    /// start-file, end-file
    std::int64_t entryId = -1;
    /// end-file: "eof", "stop", "quit", "error", "redirect"
    std::string reason;
    /// end-file with reason "error": mpv's text for the error
    std::string fileError;
    /// property-change
    std::string property;
    /// property-change; invalid when the property is unavailable
    QVariant data;
};

/// One in-process mpv player over the libmpv client API. Lives on the thread that created it; every call blocks
/// that thread until mpv answers. Events arrive through the `event` signal on the same thread.
class Mpv : public QObject {
    Q_OBJECT

public:
    /// Applies mpv command-line style options ("--name=value", "--name", "--no-name") before initialising.
    /// Throws MpvError when LC_NUMERIC is not "C" (main() must set it) or an option is rejected.
    explicit Mpv(const std::vector<std::string>& args, QObject* parent = nullptr);
    ~Mpv() override;
    Mpv(const Mpv&) = delete;
    Mpv& operator=(const Mpv&) = delete;

    /// False once mpv has shut down (e.g. after a "quit" command).
    bool alive() const { return alive_; }

    /// Runs an mpv command; `loadfile` answers a map holding "playlist_entry_id".
    QVariant command(const std::vector<std::string>& args);
    void setProperty(const std::string& name, const std::string& value);
    QVariant getProperty(const std::string& name);
    void observe(std::uint64_t id, const std::string& name);

signals:
    void event(const apollo::services::MpvEvent& event);

private:
    /// Shared with mpv's wakeup callback, which may fire on any thread until the handle is destroyed.
    struct Waker;

    static void wakeup(void* data);
    void drain();
    void check(int status, const std::string& what) const;

    mpv_handle* handle_ = nullptr;
    std::unique_ptr<Waker> waker_;
    std::atomic<bool> drainQueued_ = false;
    bool alive_ = true;
};

}  // namespace apollo::services
