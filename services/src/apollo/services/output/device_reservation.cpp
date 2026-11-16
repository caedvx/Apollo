// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/output/device_reservation.hpp"

#include <atomic>

#include <QDBusConnection>

#include "apollo/services/output/reservation_holder.hpp"

namespace apollo::services {

namespace {
std::atomic<int> nextConnection{0};
}

DeviceReservation::DeviceReservation(const std::string& device, const std::string& appName, int priority)
    : connectionName_("apollo-reserve-" + device + "-" + std::to_string(nextConnection++)) {
    auto connection = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QString::fromStdString(connectionName_));
    holder_ = std::make_unique<ReservationHolder>(connection, device, priority, appName, [](int) { return false; });
}

DeviceReservation::~DeviceReservation() {
    holder_.reset();
    QDBusConnection::disconnectFromBus(QString::fromStdString(connectionName_));
}

std::expected<void, std::string> DeviceReservation::acquire() { return holder_->acquire(); }

}  // namespace apollo::services
