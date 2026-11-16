// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/config/config_store.hpp"

#include <limits>
#include <mutex>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <system_error>

#include "apollo/services/config/atomic_file.hpp"
#include "apollo/services/config/paths.hpp"

namespace apollo::services {

namespace {

using Json = nlohmann::ordered_json;

struct BadConfig : std::runtime_error {
    using std::runtime_error::runtime_error;
};

const Json* field(const Json& root, const char* key) {
    const auto it = root.find(key);
    return it == root.end() ? nullptr : &*it;
}

void read(const Json& root, const char* key, std::string& out) {
    if (const auto* v = field(root, key)) {
        if (!v->is_string()) throw BadConfig(key);
        out = v->get<std::string>();
    }
}

void read(const Json& root, const char* key, bool& out) {
    if (const auto* v = field(root, key)) {
        if (!v->is_boolean()) throw BadConfig(key);
        out = v->get<bool>();
    }
}

void read(const Json& root, const char* key, int& out) {
    if (const auto* v = field(root, key)) {
        if (!v->is_number_integer()) throw BadConfig(key);
        const auto n = v->get<long long>();
        if (n < std::numeric_limits<int>::min() || n > std::numeric_limits<int>::max()) throw BadConfig(key);
        out = static_cast<int>(n);
    }
}

void read(const Json& root, const char* key, std::optional<std::string>& out) {
    if (const auto* v = field(root, key)) {
        if (v->is_null()) out.reset();
        else if (v->is_string()) out = v->get<std::string>();
        else throw BadConfig(key);
    }
}

void read(const Json& root, const char* key, std::map<std::string, std::string>& out) {
    if (const auto* v = field(root, key)) {
        if (!v->is_object()) throw BadConfig(key);
        std::map<std::string, std::string> map;
        for (const auto& [k, value] : v->items()) {
            if (!value.is_string()) throw BadConfig(key);
            map[k] = value.get<std::string>();
        }
        out = std::move(map);
    }
}

void read(const Json& root, const char* key, OutputMode& out) {
    if (const auto* v = field(root, key)) {
        if (v->is_string() && *v == "SHARED") out = OutputMode::Shared;
        else if (v->is_string() && *v == "EXCLUSIVE") out = OutputMode::Exclusive;
        else throw BadConfig(key);
    }
}

const char* name(OutputMode mode) {
    switch (mode) {
        case OutputMode::Shared: return "SHARED";
        case OutputMode::Exclusive: return "EXCLUSIVE";
    }
    return "EXCLUSIVE";
}

Config fromJson(const Json& root) {
    if (!root.is_object()) throw BadConfig("not an object");
    Config c;
    read(root, "serverUrl", c.serverUrl);
    read(root, "user", c.user);
    read(root, "outputMode", c.outputMode);
    read(root, "exclusiveDevice", c.exclusiveDevice);
    read(root, "continuousPlay", c.continuousPlay);
    read(root, "randomFallback", c.randomFallback);
    read(root, "keepPlayed", c.keepPlayed);
    read(root, "volume", c.volume);
    read(root, "eqEnabled", c.eqEnabled);
    read(root, "eqDefaultProfileId", c.eqDefaultProfileId);
    read(root, "eqAutoPreamp", c.eqAutoPreamp);
    read(root, "eqBindings", c.eqBindings);
    read(root, "glassStyle", c.glassStyle);
    read(root, "reduceMotion", c.reduceMotion);
    read(root, "shell", c.shell);
    read(root, "nowPlaying", c.nowPlaying);
    read(root, "musicBrainzUser", c.musicBrainzUser);
    read(root, "musicBrainzOn", c.musicBrainzOn);
    read(root, "listenBrainzOn", c.listenBrainzOn);
    read(root, "wordLyricsUrl", c.wordLyricsUrl);
    return c;
}

/// Keeps a config the app can't read as `config.json.bad`, since the next save replaces it with defaults.
/// An older .bad copy is left alone: it is the first bad file, and likely the one worth recovering.
void keepBadCopy(const std::filesystem::path& file) {
    std::error_code ec;
    if (std::filesystem::file_size(file, ec) == 0 || ec) return;
    auto bad = file;
    bad += ".bad";
    std::filesystem::copy_file(file, bad, std::filesystem::copy_options::skip_existing, ec);
}

// Saves from different threads must not share the .tmp file at once.
std::mutex saveMutex;

}  // namespace

std::string configToJson(const Config& c) {
    Json root = Json::object();
    root["serverUrl"] = c.serverUrl;
    root["user"] = c.user;
    root["outputMode"] = name(c.outputMode);
    root["exclusiveDevice"] = c.exclusiveDevice;
    root["continuousPlay"] = c.continuousPlay;
    root["randomFallback"] = c.randomFallback;
    root["keepPlayed"] = c.keepPlayed;
    root["volume"] = c.volume;
    root["eqEnabled"] = c.eqEnabled;
    root["eqDefaultProfileId"] = c.eqDefaultProfileId ? Json(*c.eqDefaultProfileId) : Json(nullptr);
    root["eqAutoPreamp"] = c.eqAutoPreamp;
    root["eqBindings"] = Json::object();
    for (const auto& [output, profile] : c.eqBindings) root["eqBindings"][output] = profile;
    root["glassStyle"] = c.glassStyle;
    root["reduceMotion"] = c.reduceMotion;
    root["shell"] = c.shell;
    root["nowPlaying"] = c.nowPlaying;
    root["musicBrainzUser"] = c.musicBrainzUser;
    root["musicBrainzOn"] = c.musicBrainzOn;
    root["listenBrainzOn"] = c.listenBrainzOn;
    root["wordLyricsUrl"] = c.wordLyricsUrl;
    return root.dump(4);
}

Config loadConfig(const std::filesystem::path& dir) {
    const auto file = dir / CONFIG_FILE;
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) return {};
    const auto text = readTextFile(file);
    if (!text) {
        keepBadCopy(file);
        return {};
    }
    try {
        return fromJson(Json::parse(*text));
    } catch (const std::exception&) {
        keepBadCopy(file);
        return {};
    }
}

void saveConfig(const std::filesystem::path& dir, const Config& config) {
    std::scoped_lock lock{saveMutex};
    writeFileAtomically(dir / CONFIG_FILE, configToJson(config));
}

}  // namespace apollo::services
