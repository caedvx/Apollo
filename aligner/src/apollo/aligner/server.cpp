// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/server.hpp"

#include <httplib.h>

#include <QString>

#include <exception>
#include <utility>

#include "apollo/aligner/record_json.hpp"
#include "apollo/error.hpp"

namespace apollo::aligner {

namespace {

// HTTP status codes, named as in the old service.
constexpr int ACCEPTED = 202;
constexpr int UNAUTHORIZED = 401;
constexpr int NOT_FOUND = 404;
constexpr int TOO_MANY_REQUESTS = 429;

bool blank(const std::string& text) { return QString::fromStdString(text).trimmed().isEmpty(); }

}  // namespace

AlignerServer::AlignerServer(RecordStore& store, WorkQueue& queue, GetSong getSong, AuthVerifier& auth, Clock clock,
                             std::int64_t priorityGapMs)
    : store_(store),
      queue_(queue),
      getSong_(std::move(getSong)),
      auth_(auth),
      clock_(std::move(clock)),
      priorityGapMs_(priorityGapMs),
      http_(std::make_unique<httplib::Server>()) {
    // httplib answers HEAD with the GET handler; the old service had no HEAD routes and said 404.
    http_->set_pre_routing_handler([](const httplib::Request& request, httplib::Response& response) {
        if (request.method != "HEAD") return httplib::Server::HandlerResponse::Unhandled;
        response.status = NOT_FOUND;
        return httplib::Server::HandlerResponse::Handled;
    });
    // ([^/]+) is one path segment, the song id; httplib has already percent-decoded the path.
    http_->Get(R"(/v1/words/([^/]+))", [this](const httplib::Request& rq, httplib::Response& rs) { words(rq, rs); });
    // The POST body means nothing here. It is read (and dropped) only when its size is announced: with neither
    // Content-Length nor chunked encoding, as from `curl -X POST`, httplib would wait for the client to hang up,
    // where the old HTTP server took it as empty. Taking a ContentReader makes httplib leave the reading to us.
    http_->Post(R"(/v1/priority/([^/]+))",
                [this](const httplib::Request& rq, httplib::Response& rs, const httplib::ContentReader& body) {
                    if (rq.has_header("Content-Length") || rq.has_header("Transfer-Encoding")) {
                        body([](const char*, std::size_t) { return true; });
                    }
                    priority(rq, rs);
                });
}

AlignerServer::~AlignerServer() { stop(); }

int AlignerServer::start(const std::string& host, int port) {
    const int bound = port == 0 ? http_->bind_to_any_port(host) : (http_->bind_to_port(host, port) ? port : -1);
    if (bound <= 0) throw ApiError{"Cannot listen on " + host + ":" + std::to_string(port)};
    listener_ = std::jthread([this] { http_->listen_after_bind(); });
    http_->wait_until_ready();
    return bound;
}

void AlignerServer::stop() {
    if (!listener_.joinable()) return;
    http_->stop();
    listener_.join();
}

std::optional<std::string> AlignerServer::authedUser(const httplib::Request& request, httplib::Response& response) {
    // The first value counts when a parameter is repeated, as in the old HTTP server.
    const std::string u = request.get_param_value("u");
    const std::string t = request.get_param_value("t");
    const std::string s = request.get_param_value("s");
    if (blank(u) || blank(t) || blank(s) || !auth_.verify(u, t, s)) {
        response.status = UNAUTHORIZED;
        return std::nullopt;
    }
    return u;
}

void AlignerServer::words(const httplib::Request& request, httplib::Response& response) {
    if (!authedUser(request, response)) return;
    const std::string id = request.matches[1];
    const std::optional<AlignRecord> record = store_.get(id);
    const QueueStatus queued = queue_.status(id);

    std::string status = "UNKNOWN";
    if (queued == QueueStatus::Running) status = "RUNNING";
    else if (record) status = statusName(record->status);
    else if (queued == QueueStatus::Queued) status = "QUEUED";
    response.set_content(wordsResponseJson(status, record), "application/json");
}

bool AlignerServer::allowPriority(const std::string& user) {
    // One limit per person however they type their name.
    const std::string key = QString::fromStdString(user).toLower().toStdString();
    const std::int64_t now = clock_();
    std::lock_guard lock(mutex_);
    const auto last = lastPriority_.find(key);
    if (last != lastPriority_.end() && now - last->second < priorityGapMs_) return false;
    lastPriority_[key] = now;
    return true;
}

void AlignerServer::priority(const httplib::Request& request, httplib::Response& response) {
    const auto user = authedUser(request, response);
    if (!user) return;
    if (!allowPriority(*user)) {
        response.status = TOO_MANY_REQUESTS;
        return;
    }
    Song song;
    try {
        song = getSong_(request.matches[1]);
    } catch (const std::exception&) {
        response.status = NOT_FOUND;
        return;
    }
    queue_.prioritise(song);
    response.status = ACCEPTED;
}

}  // namespace apollo::aligner
