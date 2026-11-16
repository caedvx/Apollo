// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/output/reservation_holder.hpp"

#include <climits>

#include <QDBusMessage>
#include <QVariantList>

namespace apollo::services {

namespace {
constexpr unsigned ALLOW_REPLACEMENT = 1;
constexpr unsigned REPLACE_EXISTING = 2;
constexpr unsigned DO_NOT_QUEUE = 4;
constexpr unsigned PRIMARY_OWNER = 1;
const char* const DEVICE_BUSY = "device is in use by another app";

/// One blocking call; the reply's arguments, or the D-Bus error text.
std::expected<QVariantList, std::string> call(QDBusConnection& connection, const QString& service, const QString& path,
                                              const QString& interface, const QString& method,
                                              const QVariantList& args) {
    auto message = QDBusMessage::createMethodCall(service, path, interface, method);
    message.setArguments(args);
    auto reply = connection.call(message);
    if (reply.type() == QDBusMessage::ErrorMessage) return std::unexpected(reply.errorMessage().toStdString());
    return reply.arguments();
}

std::expected<QVariantList, std::string> callBus(QDBusConnection& connection, const QString& method,
                                                 const QVariantList& args) {
    return call(connection, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", method, args);
}
}  // namespace

ReservationHolder::ReservationHolder(QDBusConnection connection, const std::string& device, int priority,
                                     const std::string& appName, std::function<bool(int)> onRelease)
    : connection_(std::move(connection)),
      busName_("org.freedesktop.ReserveDevice1." + device),
      path_("/org/freedesktop/ReserveDevice1/" + device),
      priority_(priority),
      appName_(QString::fromStdString(appName)),
      onRelease_(std::move(onRelease)) {
    registered_ = connection_.registerObject(QString::fromStdString(path_), this,
                                             QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties);
}

ReservationHolder::~ReservationHolder() { release(); }

bool ReservationHolder::RequestRelease(int priority) { return priority > priority_ && onRelease_(priority); }

std::expected<bool, std::string> ReservationHolder::requestName(unsigned flags) {
    auto reply = callBus(connection_, "RequestName", {QString::fromStdString(busName_), flags});
    if (!reply) return std::unexpected(reply.error());
    return !reply->isEmpty() && reply->front().toUInt() == PRIMARY_OWNER;
}

std::expected<void, std::string> ReservationHolder::acquire() {
    if (!connection_.isConnected()) return std::unexpected(connection_.lastError().message().toStdString());
    unsigned base = DO_NOT_QUEUE | (priority_ < INT_MAX ? ALLOW_REPLACEMENT : 0);
    auto first = requestName(base);
    if (!first) return std::unexpected(first.error());
    if (*first) return {};

    auto owner = callBus(connection_, "GetNameOwner", {QString::fromStdString(busName_)});
    if (!owner) return std::unexpected(owner.error());
    if (owner->isEmpty()) return std::unexpected(std::string(DEVICE_BUSY));
    auto released = call(connection_, owner->front().toString(), QString::fromStdString(path_),
                         "org.freedesktop.ReserveDevice1", "RequestRelease", {priority_});
    if (!released) return std::unexpected(released.error());
    if (released->isEmpty() || !released->front().toBool()) return std::unexpected(std::string(DEVICE_BUSY));

    auto second = requestName(base | REPLACE_EXISTING);
    if (!second) return std::unexpected(second.error());
    if (!*second) return std::unexpected(std::string(DEVICE_BUSY));
    return {};
}

void ReservationHolder::release() {
    // Releasing a name we no longer hold is harmless, so the reply is not checked.
    if (connection_.isConnected()) (void)callBus(connection_, "ReleaseName", {QString::fromStdString(busName_)});
    if (registered_) {
        connection_.unregisterObject(QString::fromStdString(path_));
        registered_ = false;
    }
}

}  // namespace apollo::services
