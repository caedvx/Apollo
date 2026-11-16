// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/output/run_command.hpp"

#include <QElapsedTimer>
#include <QProcess>
#include <QStringList>

#include <algorithm>

namespace apollo::services {

namespace {
constexpr int TIMEOUT_MS = 5000;
constexpr int KILL_WAIT_MS = 1000;
}

std::optional<std::string> runCommand(const std::vector<std::string>& cmd) {
    if (cmd.empty()) return std::nullopt;
    QStringList args;
    for (std::size_t i = 1; i < cmd.size(); ++i) args << QString::fromStdString(cmd[i]);

    // One 5 s budget covers starting and running, so a slow start doesn't buy extra time.
    QElapsedTimer clock;
    clock.start();
    auto remaining = [&] { return std::max(0, TIMEOUT_MS - static_cast<int>(clock.elapsed())); };

    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(QString::fromStdString(cmd.front()), args);
    if (!process.waitForStarted(remaining()) || !process.waitForFinished(remaining())) {
        process.kill();
        process.waitForFinished(KILL_WAIT_MS);
        return std::nullopt;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) return std::nullopt;
    return process.readAll().toStdString();
}

}  // namespace apollo::services
