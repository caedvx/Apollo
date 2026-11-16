// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <memory>
#include <stdexcept>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QElapsedTimer>
#include <QThread>

#include "apollo/services/output/device_reservation.hpp"
#include "apollo/services/output/reservation_holder.hpp"

using namespace apollo::services;

namespace {
/// A made-up device so a real card's reservation is never touched.
std::string testDevice(const char* suffix) {
    return "ApolloTest" + std::to_string(QCoreApplication::applicationPid()) + suffix;
}

/// A priority-0 owner on its own connection and thread, so it can answer RequestRelease while the test thread
/// blocks in acquire().
struct Owner {
    QString connectionName;
    QThread thread;
    std::unique_ptr<ReservationHolder> holder;

    Owner(const std::string& device, std::function<bool(int)> onRelease)
        : connectionName(QString::fromStdString("apollo-test-owner-" + device)) {
        auto connection = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connectionName);
        holder = std::make_unique<ReservationHolder>(connection, device, 0, "Apollo", std::move(onRelease));
        REQUIRE(holder->acquire());
        holder->moveToThread(&thread);
        thread.start();
    }

    ~Owner() {
        thread.quit();
        thread.wait();
        holder.reset();
        QDBusConnection::disconnectFromBus(connectionName);
    }
};

bool hasSessionBus() { return QDBusConnection::sessionBus().isConnected(); }

QString busNameOf(const std::string& device) { return QString::fromStdString("org.freedesktop.ReserveDevice1." + device); }

QString ownerOf(const std::string& device) {
    return QDBusConnection::sessionBus().interface()->serviceOwner(busNameOf(device)).value();
}
}  // namespace

TEST_CASE("takes the device from a lower-priority owner", "[output][dbus]") {
    if (!hasSessionBus()) SKIP("no D-Bus session bus");
    std::atomic<bool> released = false;
    Owner owner(testDevice("A"), [&](int) {
        released = true;
        return true;
    });
    QString ownerName = QDBusConnection(owner.connectionName).baseService();
    REQUIRE(ownerOf(testDevice("A")) == ownerName);

    DeviceReservation reservation(testDevice("A"), "Apollo");
    auto result = reservation.acquire();
    INFO((result ? std::string() : result.error()));
    REQUIRE(result);
    REQUIRE(released);
    QString now = ownerOf(testDevice("A"));
    REQUIRE_FALSE(now.isEmpty());
    REQUIRE(now != ownerName);
}

TEST_CASE("an owner whose callback throws keeps the device", "[output][dbus]") {
    if (!hasSessionBus()) SKIP("no D-Bus session bus");
    Owner owner(testDevice("D"), [](int) -> bool { throw std::runtime_error("callback failed"); });
    DeviceReservation reservation(testDevice("D"), "Apollo");
    auto result = reservation.acquire();
    REQUIRE_FALSE(result);
    REQUIRE(result.error() == "device is in use by another app");
    REQUIRE(ownerOf(testDevice("D")) == QDBusConnection(owner.connectionName).baseService());
}

TEST_CASE("acquiring a device we already hold succeeds at once", "[output][dbus]") {
    if (!hasSessionBus()) SKIP("no D-Bus session bus");
    DeviceReservation reservation(testDevice("E"), "Apollo");
    REQUIRE(reservation.acquire());
    QElapsedTimer clock;
    clock.start();
    REQUIRE(reservation.acquire());
    REQUIRE(clock.elapsed() < 1000);
}

TEST_CASE("a holder that couldn't export its object doesn't take the name", "[output][dbus]") {
    if (!hasSessionBus()) SKIP("no D-Bus session bus");
    QString connectionName = QString::fromStdString("apollo-test-export-" + testDevice("F"));
    {
        auto connection = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connectionName);
        ReservationHolder first(connection, testDevice("F"), 0, "Apollo", [](int) { return false; });
        ReservationHolder second(connection, testDevice("F"), 0, "Apollo", [](int) { return false; });
        auto result = second.acquire();
        REQUIRE_FALSE(result);
        REQUIRE(ownerOf(testDevice("F")).isEmpty());
    }
    QDBusConnection::disconnectFromBus(connectionName);
}

TEST_CASE("refused when the owner won't release", "[output][dbus]") {
    if (!hasSessionBus()) SKIP("no D-Bus session bus");
    Owner owner(testDevice("B"), [](int) { return false; });
    DeviceReservation reservation(testDevice("B"), "Apollo");
    auto result = reservation.acquire();
    REQUIRE_FALSE(result);
    REQUIRE(result.error() == "device is in use by another app");
}

TEST_CASE("free device is taken straight away", "[output][dbus]") {
    if (!hasSessionBus()) SKIP("no D-Bus session bus");
    {
        DeviceReservation reservation(testDevice("C"), "Apollo");
        REQUIRE(reservation.acquire());
    }
    DeviceReservation again(testDevice("C"), "Apollo");
    REQUIRE(again.acquire());
}
