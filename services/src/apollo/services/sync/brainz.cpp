// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/sync/brainz.hpp"

#include <QByteArray>
#include <QCryptographicHash>
#include <QRandomGenerator>
#include <QUrl>

#include <map>
#include <nlohmann/json.hpp>
#include <regex>
#include <utility>

#include "apollo/error.hpp"
#include "apollo/services/exec/cancel.hpp"

namespace apollo::services {
namespace {

constexpr const char* CLIENT = "the old package-1.0";

bool isSuccess(int status) { return status >= 200 && status < 300; }

std::string md5(const std::string& s) {
    QByteArray hash = QCryptographicHash::hash(QByteArray::fromStdString(s), QCryptographicHash::Md5);
    return hash.toHex().toStdString();
}

std::string trim(const std::string& s) {
    auto begin = s.find_first_not_of(" \t");
    if (begin == std::string::npos) return "";
    return s.substr(begin, s.find_last_not_of(" \t") - begin + 1);
}

std::string randomHex(int bytes) {
    QByteArray raw(bytes, Qt::Uninitialized);
    for (auto& b : raw) b = static_cast<char>(QRandomGenerator::system()->bounded(256));
    return raw.toHex().toStdString();
}

}  // namespace

std::string digestResponse(const std::string& user, const std::string& password, const std::string& realm,
                           const std::string& method, const std::string& uri, const std::string& nonce,
                           const std::string& nc, const std::string& cnonce, const std::optional<std::string>& qop) {
    std::string ha1 = md5(user + ":" + realm + ":" + password);
    std::string ha2 = md5(method + ":" + uri);
    if (!qop) return md5(ha1 + ":" + nonce + ":" + ha2);
    return md5(ha1 + ":" + nonce + ":" + nc + ":" + cnonce + ":" + *qop + ":" + ha2);
}

MusicBrainz::MusicBrainz(std::string user, std::string password, std::chrono::milliseconds spacing, std::string baseUrl)
    : user_(std::move(user)), password_(std::move(password)), spacing_(spacing), base_(std::move(baseUrl)) {}

void MusicBrainz::rateRelease(const std::string& releaseId, int stars) {
    HttpReply reply = paced({.url = base_ + "/release/" + releaseId,
                             .query = {{"inc", "release-groups"}, {"fmt", "json"}},
                             .headers = {{"User-Agent", BRAINZ_USER_AGENT}}});
    if (!isSuccess(reply.status)) {
        throw ApiError{"MusicBrainz couldn't find that release (" + std::to_string(reply.status) + ")"};
    }
    auto json = nlohmann::json::parse(reply.body, nullptr, false);
    std::string group;
    if (json.is_object() && json.contains("release-group") && json["release-group"].is_object()) {
        const auto& rg = json["release-group"];
        if (rg.contains("id") && rg["id"].is_string()) group = rg["id"].get<std::string>();
    }
    if (group.empty()) throw ApiError{"MusicBrainz has no release group for that release"};
    submit(R"(<release-group-list><release-group id=")" + group + R"("><user-rating>)" + std::to_string(stars * 20) +
           "</user-rating></release-group></release-group-list>");
}

void MusicBrainz::rateRecording(const std::string& recordingId, int stars) {
    submit(R"(<recording-list><recording id=")" + recordingId + R"("><user-rating>)" + std::to_string(stars * 20) +
           "</user-rating></recording></recording-list>");
}

void MusicBrainz::submit(const std::string& list) {
    std::string xml = R"(<metadata xmlns="http://musicbrainz.org/ns/mmd-2.0#">)" + list + "</metadata>";
    // "/ws/2/rating" for the real service; the base URL's own path otherwise, so tests can point elsewhere.
    std::string path = QUrl(QString::fromStdString(base_)).path().toStdString() + "/rating";
    auto send = [&](const std::optional<std::string>& auth) {
        HttpRequest request{.method = "POST",
                            .url = base_ + "/rating",
                            .query = {{"client", CLIENT}},
                            .headers = {{"User-Agent", BRAINZ_USER_AGENT},
                                        {"Content-Type", "application/xml; charset=utf-8"}},
                            .body = xml};
        if (auth) request.headers.emplace_back("Authorization", *auth);
        return paced(request);
    };
    HttpReply reply = send(std::nullopt);
    if (reply.status == 401) {
        auto challenge = reply.header("WWW-Authenticate");
        if (!challenge) throw ApiError{"MusicBrainz refused the login"};
        reply = send(digestHeader(*challenge, "POST", path + "?client=" + CLIENT));
    }
    if (!isSuccess(reply.status)) {
        if (reply.status == 401) throw ApiError{"MusicBrainz username or password is wrong"};
        throw ApiError{"MusicBrainz rating failed (" + std::to_string(reply.status) + ")"};
    }
}

HttpReply MusicBrainz::paced(const HttpRequest& request) {
    std::scoped_lock lock(gate_);
    if (last_) {
        auto wait = std::chrono::ceil<std::chrono::milliseconds>(*last_ + spacing_ - std::chrono::steady_clock::now());
        if (wait.count() > 0) cancellableSleep(wait);
    }
    struct StampLast {
        std::optional<std::chrono::steady_clock::time_point>& last;
        ~StampLast() { last = std::chrono::steady_clock::now(); }
    } stamp{last_};
    return http_.send(request);
}

std::string MusicBrainz::digestHeader(const std::string& challenge, const std::string& method,
                                      const std::string& uri) const {
    std::string rest = challenge;
    if (rest.starts_with("Digest")) rest.erase(0, 6);
    rest = trim(rest);
    static const std::regex param(R"re((\w+)=(?:"([^"]*)"|([^,\s]+)))re");
    std::map<std::string, std::string> p;
    for (auto it = std::sregex_iterator(rest.begin(), rest.end(), param); it != std::sregex_iterator(); ++it) {
        const auto& m = *it;
        p[m[1].str()] = m[2].length() > 0 ? m[2].str() : m[3].str();
    }
    auto get = [&](const std::string& key) { return p.contains(key) ? p[key] : std::string{}; };
    std::string realm = get("realm");
    std::string nonce = get("nonce");
    std::optional<std::string> qop;
    if (p.contains("qop")) {
        std::string offered = p["qop"];
        std::size_t start = 0;
        while (start <= offered.size()) {
            std::size_t comma = offered.find(',', start);
            if (comma == std::string::npos) comma = offered.size();
            if (trim(offered.substr(start, comma - start)) == "auth") {
                qop = "auth";
                break;
            }
            start = comma + 1;
        }
    }
    std::string cnonce = randomHex(8);
    std::string nc = "00000001";
    std::string response = digestResponse(user_, password_, realm, method, uri, nonce, nc, cnonce, qop);
    std::string out = R"(Digest username=")" + user_ + R"(", realm=")" + realm + R"(", nonce=")" + nonce + R"(", uri=")" +
                      uri + R"(", response=")" + response + "\"";
    if (qop) out += ", qop=" + *qop + ", nc=" + nc + R"(, cnonce=")" + cnonce + "\"";
    if (p.contains("opaque")) out += R"(, opaque=")" + p["opaque"] + "\"";
    out += ", algorithm=MD5";
    return out;
}

ListenBrainz::ListenBrainz(std::string token, std::string baseUrl)
    : token_(std::move(token)), base_(std::move(baseUrl)) {}

std::optional<std::string> ListenBrainz::validate() {
    HttpReply reply = http_.get(base_ + "/validate-token", {},
                                {{"Authorization", "Token " + token_}, {"User-Agent", BRAINZ_USER_AGENT}});
    if (!isSuccess(reply.status)) return std::nullopt;
    auto json = nlohmann::json::parse(reply.body, nullptr, false);
    if (!json.is_object()) throw ApiError{"ListenBrainz sent an unreadable reply"};
    // the old app compares the primitive's content to "true", so a string "true" counts too.
    auto valid = json.find("valid");
    bool ok = valid != json.end() && ((valid->is_boolean() && valid->get<bool>()) ||
                                      (valid->is_string() && valid->get<std::string>() == "true"));
    auto name = json.find("user_name");
    if (!ok || name == json.end() || !name->is_string()) return std::nullopt;
    return name->get<std::string>();
}

void ListenBrainz::love(const std::string& recordingId, bool on) {
    HttpReply reply = http_.send({.method = "POST",
                                  .url = base_ + "/feedback/recording-feedback",
                                  .headers = {{"Authorization", "Token " + token_},
                                              {"User-Agent", BRAINZ_USER_AGENT},
                                              {"Content-Type", "application/json"}},
                                  .body = R"({"recording_mbid":")" + recordingId + R"(","score":)" + (on ? "1" : "0") + "}"});
    if (!isSuccess(reply.status)) {
        if (reply.status == 401) throw ApiError{"ListenBrainz token is wrong"};
        throw ApiError{"ListenBrainz love failed (" + std::to_string(reply.status) + ")"};
    }
}

}  // namespace apollo::services
