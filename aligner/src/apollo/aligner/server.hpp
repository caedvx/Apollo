// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "apollo/aligner/auth.hpp"
#include "apollo/aligner/record_store.hpp"
#include "apollo/aligner/work_queue.hpp"

// cpp-httplib stays out of this header; only server.cpp includes it.
namespace httplib {
class Server;
struct Request;
struct Response;
}  // namespace httplib

namespace apollo::aligner {

/// The HTTP API, the same bytes the old service answered with:
///   GET  /v1/words/{songId}     200 `{"status":"READY|REJECTED|NO_LYRICS|UNSUPPORTED_LANGUAGE|RUNNING|QUEUED|UNKNOWN",
///                               "record":{...}|null}`
///   POST /v1/priority/{songId}  202 queued next; 429 when the same user asked less than 2 s ago; 404 unknown song
/// Every request needs Subsonic credentials (`u`, `t`, `s` query parameters), else 401. Anything else is 404.
/// Error answers have an empty body.
class AlignerServer {
public:
    /// The song's details from Navidrome; throws when there is no such song.
    using GetSong = std::function<Song(const std::string& songId)>;

    AlignerServer(RecordStore& store, WorkQueue& queue, GetSong getSong, AuthVerifier& auth,
                  Clock clock = systemMillis, std::int64_t priorityGapMs = 2'000);
    ~AlignerServer();
    AlignerServer(const AlignerServer&) = delete;
    AlignerServer& operator=(const AlignerServer&) = delete;

    /// Binds and starts answering on a background thread. Returns the port, a free one when `port` is 0.
    /// Throws ApiError when the address can't be bound.
    int start(const std::string& host, int port);
    void stop();

private:
    /// The authenticated user name, or nullopt after answering 401.
    std::optional<std::string> authedUser(const httplib::Request& request, httplib::Response& response);
    void words(const httplib::Request& request, httplib::Response& response);
    void priority(const httplib::Request& request, httplib::Response& response);
    /// True when `user` may prioritise now, and remembers that it did.
    bool allowPriority(const std::string& user);

    RecordStore& store_;
    WorkQueue& queue_;
    GetSong getSong_;
    AuthVerifier& auth_;
    Clock clock_;
    std::int64_t priorityGapMs_;

    std::mutex mutex_;
    std::map<std::string, std::int64_t> lastPriority_;

    std::unique_ptr<httplib::Server> http_;
    std::jthread listener_;
};

}  // namespace apollo::aligner
