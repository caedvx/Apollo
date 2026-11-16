// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <expected>
#include <memory>
#include <string>

namespace apollo::services {

class ReservationHolder;

/// Apollo's reservation of an ALSA card (device name `Audio<card index>`), taken from PipeWire for exclusive
/// playback. Uses its own session-bus connection; released when destroyed.
class DeviceReservation {
public:
    static constexpr int PRIORITY = 100;

    DeviceReservation(const std::string& device, const std::string& appName, int priority = PRIORITY);
    ~DeviceReservation();
    DeviceReservation(const DeviceReservation&) = delete;
    DeviceReservation& operator=(const DeviceReservation&) = delete;

    /// Empty on success, else why the device couldn't be taken.
    std::expected<void, std::string> acquire();

private:
    std::string connectionName_;
    std::unique_ptr<ReservationHolder> holder_;
};

}  // namespace apollo::services
