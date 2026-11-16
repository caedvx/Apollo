// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <expected>
#include <functional>
#include <string>

#include <QDBusConnection>
#include <QObject>
#include <QString>

namespace apollo::services {

/// Owner side of the org.freedesktop.ReserveDevice1 protocol on `connection`. Incoming RequestRelease calls are
/// answered on this object's thread, so it needs a running event loop there.
class ReservationHolder : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.ReserveDevice1")
    Q_PROPERTY(int Priority READ priority)
    Q_PROPERTY(QString ApplicationName READ applicationName)
    Q_PROPERTY(QString ApplicationDeviceName READ applicationName)

public:
    ReservationHolder(QDBusConnection connection, const std::string& device, int priority,
                      const std::string& appName, std::function<bool(int)> onRelease);
    ~ReservationHolder() override;

    /// Takes the name, asking a current owner to release it when ours is the higher priority. Every bus call
    /// gives up after 2 s.
    std::expected<void, std::string> acquire();
    void release();

    const std::string& busName() const { return busName_; }
    const std::string& path() const { return path_; }
    int priority() const { return priority_; }
    QString applicationName() const { return appName_; }

public slots:
    /// Asks onRelease when the caller's priority is higher; when it agrees, our name is released.
    bool RequestRelease(int priority);

private:
    std::expected<bool, std::string> requestName(unsigned flags);
    void releaseName();

    QDBusConnection connection_;
    std::string busName_;
    std::string path_;
    int priority_;
    QString appName_;
    std::function<bool(int)> onRelease_;
    bool registered_ = false;
};

}  // namespace apollo::services
