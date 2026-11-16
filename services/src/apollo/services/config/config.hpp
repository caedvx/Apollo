// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <map>
#include <optional>
#include <string>

namespace apollo::services {

enum class OutputMode { Shared, Exclusive };

/// Desktop settings, stored as config.json with exactly the old app's keys (see config_store.hpp).
struct Config {
    std::string serverUrl = "http://localhost:4533";
    std::string user = "Yuru";
    OutputMode outputMode = OutputMode::Exclusive;
    std::string exclusiveDevice = "hw:CARD=USB,DEV=0";
    bool continuousPlay = true;
    bool randomFallback = true;
    int keepPlayed = 5;
    int volume = 100;
    bool eqEnabled = false;
    std::optional<std::string> eqDefaultProfileId;
    bool eqAutoPreamp = true;
    /// Output id (PipeWire sink name) -> EQ profile id.
    std::map<std::string, std::string> eqBindings;
    std::string glassStyle = "Balanced";
    bool reduceMotion = false;
    std::string shell = "TopBar";
    std::string nowPlaying = "Card";
    /// MusicBrainz account for rating sync; its password lives in the keyring. Empty = not connected.
    std::string musicBrainzUser;
    bool musicBrainzOn = true;
    bool listenBrainzOn = true;
    /// Word-timing aligner base URL. Empty = derived from serverUrl.
    std::string wordLyricsUrl;

    bool operator==(const Config&) const = default;
};

}  // namespace apollo::services
