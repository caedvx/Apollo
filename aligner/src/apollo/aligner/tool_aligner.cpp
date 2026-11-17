// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/tool_aligner.hpp"

#include <QElapsedTimer>
#include <QProcess>
#include <QStringList>
#include <QTemporaryDir>

#include <sstream>
#include <utility>

#include <nlohmann/json.hpp>

#include "apollo/services/config/atomic_file.hpp"
#include "apollo/services/exec/cancel.hpp"

namespace apollo::aligner {

namespace {

constexpr int POLL_MS = 200;

QString q(const std::filesystem::path& path) { return QString::fromStdString(path.string()); }

// The last non-blank line the tool wrote to stderr: its own error message, or the end of a the external tool traceback.
std::string lastLine(const std::filesystem::path& file) {
    std::istringstream text(services::readTextFile(file).value_or(""));
    std::string line;
    std::string last;
    while (std::getline(text, line)) {
        if (line.find_first_not_of(" \t\r") != std::string::npos) last = line;
    }
    return last;
}

}  // namespace

std::string alignerInput(const Lyrics& lyrics) {
    nlohmann::ordered_json lines = nlohmann::ordered_json::array();
    for (const LyricLine& line : lyrics.lines) {
        nlohmann::ordered_json each;
        each["startMs"] = line.startMs ? nlohmann::ordered_json(*line.startMs) : nlohmann::ordered_json(nullptr);
        each["text"] = line.text;
        lines.push_back(std::move(each));
    }
    const nlohmann::ordered_json input = {{"synced", lyrics.synced}, {"lines", std::move(lines)}};
    return input.dump(-1, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

AlignOutput parseAlignerOutput(const std::string& text) {
    AlignOutput out;
    out.lyrics.synced = true;
    try {
        const nlohmann::json json = nlohmann::json::parse(text);
        for (const nlohmann::json& line : json.at("lines")) {
            std::vector<Word> words;
            if (auto it = line.find("words"); it != line.end() && it->is_array()) {
                for (const nlohmann::json& w : *it) {
                    out.scores.push_back(w.at("score").get<float>());
                    words.push_back(Word{w.at("startMs").get<std::int64_t>(), w.at("endMs").get<std::int64_t>(),
                                         w.at("text").get<std::string>()});
                }
            }
            out.lyrics.lines.push_back(
                LyricLine{line.at("startMs").get<std::int64_t>(), line.at("text").get<std::string>(), std::move(words)});
        }
    } catch (const nlohmann::json::exception& e) {
        throw AlignFailed(std::string("unreadable output: ") + e.what());
    }
    return out;
}

ToolAligner::ToolAligner(std::filesystem::path tool, std::filesystem::path script,
                             std::chrono::milliseconds timeout)
    : tool_(std::move(tool)), script_(std::move(script)), timeout_(timeout) {}

AlignOutput ToolAligner::align(const std::filesystem::path& audio, const Lyrics& lyrics, const std::string& language) {
    // QTemporaryDir removes itself and everything in it when it goes out of scope.
    QTemporaryDir dir;
    if (!dir.isValid()) throw AlignFailed("no temp dir");
    const std::filesystem::path root = dir.path().toStdString();
    const auto input = root / "in.json";
    const auto output = root / "out.json";
    const auto errors = root / "err.txt";
    services::writeFileAtomically(input, alignerInput(lyrics));

    QProcess process;
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(q(errors));
    process.start("nice", {"-n", "15", q(tool_), q(script_), "--audio", q(audio), "--lyrics", q(input), "--lang",
                           QString::fromStdString(language), "--out", q(output)});
    if (!process.waitForStarted()) throw AlignFailed("cannot start nice");

    // Wait in short slices so a stop request is noticed within POLL_MS rather than after the whole run.
    QElapsedTimer elapsed;
    elapsed.start();
    while (process.state() != QProcess::NotRunning && !process.waitForFinished(POLL_MS)) {
        const bool stopped = services::currentStop().stop_requested();
        if (stopped || elapsed.elapsed() >= timeout_.count()) {
            process.kill();
            process.waitForFinished();
            services::throwIfStopped();
            throw AlignFailed("timed out after " + std::to_string(timeout_.count() / 1000) + "s");
        }
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const std::string reason = lastLine(errors);
        throw AlignFailed(reason.empty() ? "exit " + std::to_string(process.exitCode()) : reason);
    }
    const auto text = services::readTextFile(output);
    if (!text) throw AlignFailed("no output");
    return parseAlignerOutput(*text);
}

}  // namespace apollo::aligner
