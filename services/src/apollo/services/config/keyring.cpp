// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/config/keyring.hpp"

#include <QProcess>
#include <QString>
#include <QStringList>

namespace apollo::services {

namespace {

constexpr int TIMEOUT_MS = 5000;

QStringList withAttrs(QStringList args, const std::string& user) {
    args << "service" << "apollo" << "user" << QString::fromStdString(user);
    return args;
}

/// Waits like the old app's waitFor(5 s); a process still running after that is killed and counts as a failure.
bool finished(QProcess& process) {
    if (process.waitForFinished(TIMEOUT_MS)) return true;
    process.kill();
    process.waitForFinished(TIMEOUT_MS);
    return false;
}

bool succeeded(QProcess& process) {
    return finished(process) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

}  // namespace

Keyring::Keyring(std::string program) : program_(std::move(program)) {}

std::optional<std::string> Keyring::get(const std::string& user) const {
    QProcess process;
    process.start(QString::fromStdString(program_), withAttrs({"lookup"}, user));
    if (!process.waitForStarted(TIMEOUT_MS)) return std::nullopt;
    process.closeWriteChannel();
    if (!succeeded(process)) return std::nullopt;
    auto out = process.readAllStandardOutput().toStdString();
    if (out.empty()) return std::nullopt;
    while (!out.empty() && out.back() == '\n') out.pop_back();
    return out;
}

bool Keyring::set(const std::string& user, const std::string& password, const std::string& label) const {
    QProcess process;
    process.start(QString::fromStdString(program_),
                  withAttrs({"store", "--label=" + QString::fromStdString(label)}, user));
    if (!process.waitForStarted(TIMEOUT_MS)) return false;
    process.write(password.data(), static_cast<qint64>(password.size()));
    process.closeWriteChannel();
    return succeeded(process);
}

bool Keyring::clear(const std::string& user) const {
    QProcess process;
    process.start(QString::fromStdString(program_), withAttrs({"clear"}, user));
    if (!process.waitForStarted(TIMEOUT_MS)) return false;
    process.closeWriteChannel();
    // As the old app: true when it finished in time, whatever its exit code.
    return finished(process);
}

}  // namespace apollo::services
