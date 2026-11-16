// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/eq/output_watcher.hpp"

#include <QProcess>
#include <QStringList>
#include <QTimer>

#include <utility>

namespace apollo::services {

namespace output_watcher {

bool isOutputEvent(std::string_view line) { return line.contains("on server") || line.contains("on sink"); }

std::optional<std::string> parseDefaultSink(std::string_view output, bool succeeded) {
    constexpr std::string_view SPACE = " \t\r\n\f\v";
    std::size_t first = output.find_first_not_of(SPACE);
    if (!succeeded || first == std::string_view::npos) return std::nullopt;
    std::size_t last = output.find_last_not_of(SPACE);
    return std::string(output.substr(first, last - first + 1));
}

std::optional<std::string> outputIdFor(const Config& config, const std::optional<std::string>& defaultSink) {
    if (config.outputMode == OutputMode::Exclusive) return "alsa:" + config.exclusiveDevice;
    if (!defaultSink) return std::nullopt;
    return "pipewire:" + *defaultSink;
}

}  // namespace output_watcher

namespace {

constexpr int SINK_TIMEOUT_MS = 3000;
constexpr int KILL_WAIT_MS = 1000;

QString program(const std::vector<std::string>& command) {
    return command.empty() ? QString() : QString::fromStdString(command.front());
}

QStringList arguments(const std::vector<std::string>& command) {
    QStringList out;
    for (std::size_t i = 1; i < command.size(); ++i) out << QString::fromStdString(command[i]);
    return out;
}

bool succeeded(const QProcess& p) { return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0; }

}  // namespace

OutputWatcher::OutputWatcher(std::function<Config()> config, QObject* parent)
    : OutputWatcher(std::move(config), Options{}, parent) {}

OutputWatcher::OutputWatcher(std::function<Config()> config, Options options, QObject* parent)
    : QObject(parent), config_(std::move(config)), options_(std::move(options)) {
    qRegisterMetaType<std::optional<std::string>>();
    Config c = config_();
    std::optional<std::string> sink;
    // The first answer is waited for, so the EQ starts on the right profile.
    if (c.outputMode == OutputMode::Shared) {
        QProcess p;
        p.start(program(options_.defaultSinkCommand), arguments(options_.defaultSinkCommand));
        if (p.waitForFinished(SINK_TIMEOUT_MS)) {
            sink = output_watcher::parseDefaultSink(p.readAllStandardOutput().toStdString(), succeeded(p));
        } else {
            p.kill();
            p.waitForFinished(KILL_WAIT_MS);
        }
    }
    outputId_ = output_watcher::outputIdFor(c, sink);
    startSubscriber();
}

OutputWatcher::~OutputWatcher() { close(); }

void OutputWatcher::refresh() {
    Config c = config_();
    if (c.outputMode == OutputMode::Exclusive) {
        ++latestQuery_;
        apply(output_watcher::outputIdFor(c, std::nullopt));
        return;
    }
    int query = ++latestQuery_;
    auto* p = new QProcess(this);
    auto* timeout = new QTimer(p);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, p, &QProcess::kill);
    connect(p, &QProcess::finished, this, [this, p, query] {
        if (query == latestQuery_) {
            auto sink = output_watcher::parseDefaultSink(p->readAllStandardOutput().toStdString(), succeeded(*p));
            apply(output_watcher::outputIdFor(config_(), sink));
        }
        p->deleteLater();
    });
    connect(p, &QProcess::errorOccurred, this, [this, p, query](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        if (query == latestQuery_) apply(std::nullopt);
        p->deleteLater();
    });
    p->start(program(options_.defaultSinkCommand), arguments(options_.defaultSinkCommand));
    timeout->start(SINK_TIMEOUT_MS);
}

void OutputWatcher::close() {
    closed_ = true;
    if (subscriber_ == nullptr) return;
    QProcess* p = std::exchange(subscriber_, nullptr);
    p->disconnect(this);
    p->kill();
    p->waitForFinished(KILL_WAIT_MS);
    // close() may run inside one of p's own signals (a slot on outputChanged), so it can't be deleted right now.
    p->deleteLater();
}

void OutputWatcher::startSubscriber() {
    if (closed_) return;
    auto* p = new QProcess(this);
    subscriber_ = p;
    p->setProcessChannelMode(QProcess::MergedChannels);
    connect(p, &QProcess::readyReadStandardOutput, this, &OutputWatcher::readSubscriber);
    // The handlers keep their own `p`: reading the last lines can emit outputChanged, and a slot may call close(),
    // which clears subscriber_.
    connect(p, &QProcess::finished, this, [this, p] {
        readSubscriber();
        if (subscriber_ == p) subscriber_ = nullptr;
        p->deleteLater();
        if (!closed_) QTimer::singleShot(options_.retry, this, &OutputWatcher::startSubscriber);
    });
    // A subscriber that can't start at all (no pactl) is given up on, as in the old app.
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) return;
        if (subscriber_ == p) subscriber_ = nullptr;
        p->deleteLater();
    });
    p->start(program(options_.subscribeCommand), arguments(options_.subscribeCommand));
}

void OutputWatcher::readSubscriber() {
    if (subscriber_ == nullptr) return;
    bool changed = false;
    while (subscriber_->canReadLine()) {
        if (output_watcher::isOutputEvent(subscriber_->readLine().toStdString())) changed = true;
    }
    if (changed) refresh();
}

void OutputWatcher::apply(const std::optional<std::string>& outputId) {
    if (outputId == outputId_) return;
    outputId_ = outputId;
    emit outputChanged(outputId_);
}

}  // namespace apollo::services
