// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace apollo::services {

/// Password storage through libsecret's `secret-tool`; every call fails soft when no keyring is available.
/// Entries carry the attributes `service=apollo user=<user>`, shared with the old app. Calls block for up to
/// 5 s each, so run them on an Executor.
class Keyring {
public:
    /// Keyring entries for the rating-sync services, kept apart from the Navidrome login.
    static constexpr std::string_view LISTENBRAINZ_KEY = "listenbrainz";
    static std::string musicBrainzKey(const std::string& user) { return "musicbrainz:" + user; }

    /// `program` is the secret-tool to run; tests pass a fake script.
    explicit Keyring(std::string program = "secret-tool");

    std::optional<std::string> get(const std::string& user) const;
    bool set(const std::string& user, const std::string& password,
             const std::string& label = "Apollo (Navidrome)") const;
    bool clear(const std::string& user) const;

private:
    std::string program_;
};

}  // namespace apollo::services
