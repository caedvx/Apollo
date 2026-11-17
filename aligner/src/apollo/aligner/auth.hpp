// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <tuple>

#include "apollo/aligner/record_store.hpp"
#include "apollo/services/net/http.hpp"

namespace apollo::aligner {

/// Checks Subsonic token credentials: user `u`, token `t` = md5(password + salt), salt `s`.
class AuthVerifier {
public:
    virtual ~AuthVerifier() = default;
    virtual bool verify(const std::string& u, const std::string& t, const std::string& s) = 0;
};

/// Asks Navidrome itself: the credentials are good when `/rest/ping` with them answers status "ok". Any failure
/// (server down, bad JSON) is a no. Blocking.
class NavidromeAuth : public AuthVerifier {
public:
    explicit NavidromeAuth(std::string serverUrl);
    bool verify(const std::string& u, const std::string& t, const std::string& s) override;

private:
    std::string serverUrl_;
    services::HttpClient http_;
};

/// Remembers credentials that passed for ten minutes, so a client polling for words doesn't ping the server on
/// every request. Failures are never remembered. Thread-safe.
class CachingAuthVerifier : public AuthVerifier {
public:
    explicit CachingAuthVerifier(AuthVerifier& delegate, Clock clock = systemMillis, std::int64_t ttlMs = 10 * 60'000);
    bool verify(const std::string& u, const std::string& t, const std::string& s) override;

private:
    AuthVerifier& delegate_;
    Clock clock_;
    std::int64_t ttlMs_;
    std::mutex mutex_;
    std::map<std::tuple<std::string, std::string, std::string>, std::int64_t> passedAt_;
};

}  // namespace apollo::aligner
