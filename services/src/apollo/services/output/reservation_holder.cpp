// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/output/reservation_holder.hpp"

#include <climits>

#include <QDBusError>
#include <QDBusMessage>
#include <QVariantList>

namespace apollo::services {

namespace {
constexpr unsigned ALLOW_REPLACEMENT = 1;
constexpr unsigned REPLACE_EXISTING = 2;
constexpr unsigned DO_NOT_QUEUE = 4;
constexpr unsigned PRIMARY_OWNER = 1;
constexpr unsigned ALREADY_OWNER = 4;
// Every peer here is local and should answer at once; the 25 s default would freeze playback start.
constexpr int CALL_TIMEOUT_MS = 2000;
const char* const DEVICE_BUSY = "device is in use by another app";
const QString NAME_HAS_NO_OWNER = QStringLiteral("org.freedesktop.DBus.Error.NameHasNoOwner");

/// One blocking call; the reply's arguments, or the D-Bus error.
std::expected<QVariantList, QDBusError> call(QDBusConnection& connection, const QString& service, const QString& path,
                                             const QString& interface, const QString& method,
                                             const QVariantList& args) {
    auto message = QDBusMessage::createMethodCall(service, path, interface, method);
    message.setArguments(args);
    auto reply = connection.call(message, QDBus::Block, CALL_TIMEOUT_MS);
    if (reply.type() == QDBusMessage::ErrorMessage) return std::unexpected(QDBusError(reply));
    return reply.arguments();
}

std::expected<QVariantList, QDBusError> callBus(QDBusConnection& connection, const QString& method,
                                                const QVariantList& args) {
    return call(connection, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", method, args);
}

std::unexpected<std::string> failure(const QDBusError& error) { return std::unexpected(error.message().toStdString()); }

std::unexpected<std::string> busy() { return std::unexpected(std::string(DEVICE_BUSY)); }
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

// Agreeing means giving the device up, so our name is released before the reply goes out.
bool ReservationHolder::RequestRelease(int priority) {
    if (priority <= priority_) return false;
    bool agreed = false;
    try {
        agreed = onRelease_(priority);
    } catch (...) {
        // An exception must not unwind into QtDBus; a callback that failed hasn't let go of the device.
        return false;
    }
    if (agreed) releaseName();
    return agreed;
}

std::expected<bool, std::string> ReservationHolder::requestName(unsigned flags) {
    auto reply = callBus(connection_, "RequestName", {QString::fromStdString(busName_), flags});
    if (!reply) return failure(reply.error());
    if (reply->isEmpty()) return false;
    unsigned result = reply->front().toUInt();
    return result == PRIMARY_OWNER || result == ALREADY_OWNER;
}

std::expected<void, std::string> ReservationHolder::acquire() {
    if (!connection_.isConnected()) return std::unexpected(connection_.lastError().message().toStdString());
    // Without our object on the bus no one could ask us to release, so don't take the name.
    if (!registered_) return std::unexpected("cannot export " + path_ + " on D-Bus");
    unsigned base = DO_NOT_QUEUE | (priority_ < INT_MAX ? ALLOW_REPLACEMENT : 0);
    auto first = requestName(base);
    if (!first) return std::unexpected(first.error());
    if (*first) return {};

    auto owner = callBus(connection_, "GetNameOwner", {QString::fromStdString(busName_)});
    if (!owner && owner.error().name() == NAME_HAS_NO_OWNER) {
        // The owner left between the two calls, so the name is free now.
        auto again = requestName(base);
        if (!again) return std::unexpected(again.error());
        if (!*again) return busy();
        return {};
    }
    if (!owner) return failure(owner.error());
    if (owner->isEmpty()) return busy();
    auto released = call(connection_, owner->front().toString(), QString::fromStdString(path_),
                         "org.freedesktop.ReserveDevice1", "RequestRelease", {priority_});
    if (!released) return failure(released.error());
    if (released->isEmpty() || !released->front().toBool()) return busy();

    auto second = requestName(base | REPLACE_EXISTING);
    if (!second) return std::unexpected(second.error());
    if (!*second) return busy();
    return {};
}

void ReservationHolder::releaseName() {
    // Releasing a name we no longer hold is harmless, so the reply is not checked.
    if (connection_.isConnected()) (void)callBus(connection_, "ReleaseName", {QString::fromStdString(busName_)});
}

void ReservationHolder::release() {
    releaseName();
    if (registered_) {
        connection_.unregisterObject(QString::fromStdString(path_));
        registered_ = false;
    }
}

}  // namespace apollo::services
