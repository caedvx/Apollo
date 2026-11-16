// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QMetaType>
#include <QObject>

#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "apollo/services/config/config.hpp"

class QProcess;

namespace apollo::services {

namespace output_watcher {

/// A `pactl subscribe` line that can change the default sink.
bool isOutputEvent(std::string_view line);
/// `pactl get-default-sink` output: the trimmed sink name, nullopt when it failed or printed nothing.
std::optional<std::string> parseDefaultSink(std::string_view output, bool succeeded);
/// "alsa:<device>" in exclusive mode, "pipewire:<sink>" in shared mode (nullopt without a sink).
std::optional<std::string> outputIdFor(const Config& config, const std::optional<std::string>& defaultSink);

}  // namespace output_watcher

/// Current output id: the PipeWire default sink in shared mode, the ALSA device in exclusive mode.
/// Lives on the UI thread; follows `pactl subscribe`, restarting it after `retry` if it exits.
class OutputWatcher : public QObject {
    Q_OBJECT

public:
    struct Options {
        std::chrono::milliseconds retry{2000};
        std::vector<std::string> subscribeCommand{"pactl", "subscribe"};
        std::vector<std::string> defaultSinkCommand{"pactl", "get-default-sink"};
    };

    explicit OutputWatcher(std::function<Config()> config, QObject* parent = nullptr);
    OutputWatcher(std::function<Config()> config, Options options, QObject* parent = nullptr);
    ~OutputWatcher() override;

    const std::optional<std::string>& outputId() const { return outputId_; }
    /// Re-reads the output id; in shared mode the answer arrives asynchronously.
    void refresh();
    /// Stops following and never restarts the subscriber. Safe to call from a slot connected to outputChanged.
    void close();

signals:
    /// Registered as a metatype below, so it can also cross threads in a queued connection.
    void outputChanged(const std::optional<std::string>& outputId);

private:
    void startSubscriber();
    void readSubscriber();
    void apply(const std::optional<std::string>& outputId);

    std::function<Config()> config_;
    Options options_;
    std::optional<std::string> outputId_;
    QProcess* subscriber_ = nullptr;
    bool closed_ = false;
    int latestQuery_ = 0;
};

}  // namespace apollo::services

Q_DECLARE_METATYPE(std::optional<std::string>)
