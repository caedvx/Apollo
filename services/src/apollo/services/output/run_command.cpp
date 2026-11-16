// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/output/run_command.hpp"

#include <QProcess>
#include <QStringList>

namespace apollo::services {

namespace {
constexpr int TIMEOUT_MS = 5000;
}

std::optional<std::string> runCommand(const std::vector<std::string>& cmd) {
    if (cmd.empty()) return std::nullopt;
    QStringList args;
    for (std::size_t i = 1; i < cmd.size(); ++i) args << QString::fromStdString(cmd[i]);

    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(QString::fromStdString(cmd.front()), args);
    if (!process.waitForStarted(TIMEOUT_MS)) return std::nullopt;
    if (!process.waitForFinished(TIMEOUT_MS)) {
        process.kill();
        process.waitForFinished();
        return std::nullopt;
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) return std::nullopt;
    return process.readAll().toStdString();
}

}  // namespace apollo::services
