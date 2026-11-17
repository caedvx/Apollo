// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/auth.hpp"

#include <cstdio>
#include <exception>
#include <utility>

#include <nlohmann/json.hpp>

namespace apollo::aligner {

NavidromeAuth::NavidromeAuth(std::string serverUrl) : serverUrl_(std::move(serverUrl)) {
    while (!serverUrl_.empty() && serverUrl_.back() == '/') serverUrl_.pop_back();
}

bool NavidromeAuth::verify(const std::string& u, const std::string& t, const std::string& s) {
    try {
        const services::HttpReply reply = http_.get(
            serverUrl_ + "/rest/ping",
            {{"u", u}, {"t", t}, {"s", s}, {"v", "1.16.1"}, {"c", "ApolloAligner"}, {"f", "json"}});
        if (reply.status < 200 || reply.status > 299) return false;
        const nlohmann::json json = nlohmann::json::parse(reply.body, nullptr, false);
        const nlohmann::json status = json.value("/subsonic-response/status"_json_pointer, nlohmann::json());
        return status.is_string() && status.get<std::string>() == "ok";
    } catch (const std::exception&) {
        // No message: it holds the request URL with the caller's token.
        std::fputs("auth ping failed\n", stderr);
        return false;
    }
}

CachingAuthVerifier::CachingAuthVerifier(AuthVerifier& delegate, Clock clock, std::int64_t ttlMs)
    : delegate_(delegate), clock_(std::move(clock)), ttlMs_(ttlMs) {}

bool CachingAuthVerifier::verify(const std::string& u, const std::string& t, const std::string& s) {
    const auto key = std::make_tuple(u, t, s);
    const std::int64_t now = clock_();
    {
        std::lock_guard lock(mutex_);
        if (const auto it = passedAt_.find(key); it != passedAt_.end() && now - it->second < ttlMs_) return true;
        std::erase_if(passedAt_, [&](const auto& entry) { return now - entry.second >= ttlMs_; });
    }
    // Asked without the lock, so one slow ping doesn't hold up every other request.
    if (!delegate_.verify(u, t, s)) return false;
    std::lock_guard lock(mutex_);
    passedAt_[key] = now;
    return true;
}

}  // namespace apollo::aligner
