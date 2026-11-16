// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

class QThread;
class QTcpServer;

namespace apollo::test {

struct FakeRequest {
    std::string method;
    /// Path only, percent-decoded, e.g. "/rest/getAlbum".
    std::string path;
    /// Query parameters, then form fields for x-www-form-urlencoded bodies, all decoded, in order.
    std::vector<std::pair<std::string, std::string>> params;
    /// Lower-cased names.
    std::map<std::string, std::string> headers;
    std::string body;

    /// First value of a query or form parameter, or "" when absent.
    std::string param(const std::string& name) const;
};

struct FakeResponse {
    int status = 200;
    std::string body;
    std::vector<std::pair<std::string, std::string>> headers;
    /// Answer only after this long, for timeout and cancellation tests.
    std::chrono::milliseconds delay{0};
};

/// A tiny HTTP/1.1 server on 127.0.0.1 with a free port, running on its own thread so blocking HttpClient calls on
/// the test thread work. Every connection gets one answer and is closed.
class FakeHttpServer {
public:
    using Handler = std::function<FakeResponse(const FakeRequest&)>;

    explicit FakeHttpServer(Handler handler);
    ~FakeHttpServer();
    FakeHttpServer(const FakeHttpServer&) = delete;
    FakeHttpServer& operator=(const FakeHttpServer&) = delete;

    /// "http://127.0.0.1:<port>"
    std::string url() const;
    std::vector<FakeRequest> requests() const;
    void setHandler(Handler handler);

private:
    FakeResponse handle(const FakeRequest& request);

    mutable std::mutex mutex_;
    Handler handler_;
    std::vector<FakeRequest> requests_;
    std::unique_ptr<QThread> thread_;
    QTcpServer* server_ = nullptr;
    int port_ = 0;
};

}  // namespace apollo::test
