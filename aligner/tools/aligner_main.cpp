// SPDX-License-Identifier: AGPL-3.0-or-later
// apollo-aligner: computes per-word lyric timings in the background and serves them to the Apollo apps.

#include <pthread.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QTemporaryFile>

#include "apollo/aligner/aging_lyrics_store.hpp"
#include "apollo/aligner/align_job.hpp"
#include "apollo/aligner/auth.hpp"
#include "apollo/aligner/config.hpp"
#include "apollo/aligner/gpu_guard.hpp"
#include "apollo/aligner/onnx_aligner.hpp"
#include "apollo/aligner/record_json.hpp"
#include "apollo/aligner/record_store.hpp"
#include "apollo/aligner/server.hpp"
#include "apollo/aligner/work_queue.hpp"
#include "apollo/lyrics/lyrics_finder.hpp"
#include "apollo/services/config/keyring.hpp"
#include "apollo/services/exec/cancel.hpp"
#include "apollo/services/lyrics/qt_lyrics_http.hpp"
#include "apollo/services/net/http.hpp"
#include "apollo/services/subsonic/subsonic_client.hpp"

using namespace apollo;
using namespace apollo::aligner;
namespace fs = std::filesystem;

namespace {

// Exit codes the systemd unit knows: 2 (bad config) is not worth restarting for.
constexpr int EXIT_CONFIG = 2;
constexpr int EXIT_NO_PASSWORD = 3;
constexpr int EXIT_FAILED = 1;

fs::path home() { return QDir::homePath().toStdString(); }

/// Logs one line per song: "<id> <STATUS> <mean or -> <ms>ms", or "<id> failed: <why>".
class LoggedRunner : public AlignRunner {
public:
    explicit LoggedRunner(AlignRunner& job) : job_(job) {}

    AlignRecord run(const Song& song) override {
        const std::int64_t started = systemMillis();
        try {
            const AlignRecord record = job_.run(song);
            const std::string mean = record.meanScore ? recordFloat(*record.meanScore) : "-";
            std::printf("%s %s %s %lldms\n", song.id.c_str(), std::string(statusName(record.status)).c_str(),
                        mean.c_str(), static_cast<long long>(systemMillis() - started));
            return record;
        } catch (const AlignFailed& e) {
            std::fprintf(stderr, "%s failed: %s\n", song.id.c_str(), e.what());
            throw;
        } catch (const std::exception&) {
            // Other errors can carry a request URL with the Subsonic token, so their text stays out of the log.
            if (!services::currentStop().stop_requested()) std::fprintf(stderr, "%s failed: error\n", song.id.c_str());
            throw;
        }
    }

private:
    AlignRunner& job_;
};

/// Streams the song from Navidrome into a temp file for the aligner.
fs::path fetchAudio(services::SubsonicClient& api, const Song& song) {
    services::HttpClient http;
    services::HttpRequest request;
    request.url = api.streamUrl(song.id);
    request.timeout = std::chrono::minutes(10);
    const services::HttpReply reply = http.send(request);
    if (reply.status < 200 || reply.status > 299) throw AlignFailed("stream " + std::to_string(reply.status));

    QTemporaryFile file(QDir::tempPath() + "/apollo-align-XXXXXX.audio");
    file.setAutoRemove(false);  // AlignJob deletes it when it is done
    if (!file.open()) throw AlignFailed("cannot create temp file");
    const fs::path path = file.fileName().toStdString();
    const auto written = file.write(reply.body.data(), static_cast<qint64>(reply.body.size()));
    file.close();
    if (written != static_cast<qint64>(reply.body.size())) {
        fs::remove(path);
        throw AlignFailed("cannot write temp file");
    }
    return path;
}

}  // namespace

int main(int argc, char** argv) {
    // SIGTERM (systemctl stop) and SIGINT are taken by sigwait() below instead of killing the process. Blocking
    // them before any thread starts means every thread inherits the mask, so only that call sees them.
    sigset_t stopSignals;
    sigemptyset(&stopSignals);
    sigaddset(&stopSignals, SIGTERM);
    sigaddset(&stopSignals, SIGINT);
    pthread_sigmask(SIG_BLOCK, &stopSignals, nullptr);
    // The journal reads stdout through a pipe; flush every line rather than every 4 KiB.
    std::setvbuf(stdout, nullptr, _IOLBF, 0);

    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("apollo-aligner");
    QCommandLineParser options;
    options.setApplicationDescription("Word-timing aligner for Apollo");
    options.addHelpOption();
    const QCommandLineOption configOption("config", "Config file.", "file",
                                          QString::fromStdString((home() / ".config/apollo/aligner.json").string()));
    const QCommandLineOption recordsOption("records", "Record store directory.", "dir",
                                           QString::fromStdString((home() / ".local/share/apollo/word-lyrics").string()));
    const QCommandLineOption cacheOption("lyrics-cache", "Lyrics cache directory.", "dir",
                                         QString::fromStdString((home() / ".cache/apollo/aligner-lyrics").string()));
    const QCommandLineOption modelsOption("models", "Model directory, instead of the config's.", "dir");
    const QCommandLineOption portOption("port", "Port to listen on, instead of the config's.", "port");
    const QCommandLineOption noBackfillOption("no-backfill", "Align only songs a client asks for.");
    options.addOptions({configOption, recordsOption, cacheOption, modelsOption, portOption, noBackfillOption});
    options.process(app);

    AlignerConfig config;
    try {
        config = loadConfig(options.value(configOption).toStdString());
    } catch (const ConfigError& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return EXIT_CONFIG;
    }
    if (options.isSet(portOption)) config.port = options.value(portOption).toInt();
    if (options.isSet(modelsOption)) config.models = options.value(modelsOption).toStdString();
    if (config.models.empty()) config.models = (home() / ".local/share/apollo/aligner/models").string();
    if (config.port < 1 || config.port > 65535) {
        std::fprintf(stderr, "bad port %d\n", config.port);
        return EXIT_CONFIG;
    }
    const std::optional<std::string> password = services::Keyring().get(config.user);
    if (!password) {
        std::fprintf(stderr, "no keyring password for %s (secret-tool lookup service apollo user %s)\n",
                     config.user.c_str(), config.user.c_str());
        return EXIT_NO_PASSWORD;
    }

    try {
        services::SubsonicClient api(config.serverUrl, config.user, *password, {}, "ApolloAligner");
        RecordStore store(options.value(recordsOption).toStdString());
        AgingLyricsStore lyricsCache(options.value(cacheOption).toStdString());
        services::QtLyricsHttp lyricsHttp;
        LyricsFinder finder(api, lyricsHttp, lyricsCache, services::cancellableSleep);
        OnnxAligner aligner(config.models);

        AlignJob job(
            store, [&](const Song& song) { return finder.lyrics(song); },
            [&](const Song& song) { return fetchAudio(api, song); }, aligner, Gate{}, systemMillis);
        LoggedRunner logged(job);
        NvidiaGpuGuard gpu;
        WorkQueue queue(logged, [&] { return walkLibrary(api); }, gpu, store);

        NavidromeAuth navidrome(config.serverUrl);
        CachingAuthVerifier auth(navidrome);
        AlignerServer server(store, queue, [&](const std::string& id) { return api.getSong(id); }, auth);

        queue.start(!options.isSet(noBackfillOption));
        server.start("127.0.0.1", config.port);
        std::printf("aligner listening on 127.0.0.1:%d\n", config.port);

        int received = 0;
        sigwait(&stopSignals, &received);
        server.stop();
        queue.stop();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "aligner: %s\n", e.what());
        return EXIT_FAILED;
    }
    return 0;
}
