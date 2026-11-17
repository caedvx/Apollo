// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/eq/file_portal.hpp"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QPointer>
#include <QRandomGenerator>
#include <QUrl>

#include "apollo/services/exec/executor.hpp"

namespace {

// The portal's file filters have the D-Bus type a(sa(us)): a list of (name, list of (kind, pattern)), where kind 0
// is a glob and 1 a MIME type. Qt marshals custom structs through these operators once the types are registered.
struct PortalPattern {
    uint kind = 0;
    QString pattern;
};
struct PortalFilter {
    QString name;
    QList<PortalPattern> patterns;
};

QDBusArgument& operator<<(QDBusArgument& arg, const PortalPattern& p) {
    arg.beginStructure();
    arg << p.kind << p.pattern;
    arg.endStructure();
    return arg;
}
const QDBusArgument& operator>>(const QDBusArgument& arg, PortalPattern& p) {
    arg.beginStructure();
    arg >> p.kind >> p.pattern;
    arg.endStructure();
    return arg;
}
QDBusArgument& operator<<(QDBusArgument& arg, const PortalFilter& f) {
    arg.beginStructure();
    arg << f.name << f.patterns;
    arg.endStructure();
    return arg;
}
const QDBusArgument& operator>>(const QDBusArgument& arg, PortalFilter& f) {
    arg.beginStructure();
    arg >> f.name >> f.patterns;
    arg.endStructure();
    return arg;
}

}  // namespace

Q_DECLARE_METATYPE(PortalPattern)
Q_DECLARE_METATYPE(PortalFilter)

namespace apollo::ui {

namespace {
const QString PORTAL = QStringLiteral("org.freedesktop.portal.Desktop");
const QString PORTAL_PATH = QStringLiteral("/org/freedesktop/portal/desktop");
const QString CHOOSER = QStringLiteral("org.freedesktop.portal.FileChooser");
const QString REQUEST = QStringLiteral("org.freedesktop.portal.Request");
}  // namespace

FilePortal::FilePortal(QObject* parent) : QObject(parent) {
    qDBusRegisterMetaType<PortalPattern>();
    qDBusRegisterMetaType<QList<PortalPattern>>();
    qDBusRegisterMetaType<PortalFilter>();
    qDBusRegisterMetaType<QList<PortalFilter>>();
}

FilePortal::~FilePortal() { stopListening(); }

QString FilePortal::requestPath(const QString& uniqueName, const QString& token) {
    QString sender = uniqueName;
    if (sender.startsWith(u':')) sender.remove(0, 1);
    sender.replace(u'.', u'_');
    return PORTAL_PATH + QStringLiteral("/request/") + sender + u'/' + token;
}

std::optional<QString> FilePortal::pickedPath(uint response, const QVariantMap& results) {
    if (response != 0) return std::nullopt;
    const QStringList uris = results.value(QStringLiteral("uris")).toStringList();
    if (uris.isEmpty()) return std::nullopt;
    const QUrl url(uris.first());
    if (!url.isLocalFile()) return std::nullopt;
    return url.toLocalFile();
}

QString FilePortal::nameOf(const QString& path) { return QFileInfo(path).completeBaseName(); }

void FilePortal::open(const QString& title) {
    if (busy()) return;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        emit unavailable();
        return;
    }
    // Listen before asking, on the path the answer will come from, so a quick answer can't be missed.
    const QString token = QStringLiteral("apollo%1").arg(QRandomGenerator::global()->generate());
    listen(requestPath(bus.baseService(), token));

    const PortalFilter text{QStringLiteral("EQ export (.txt)"), {{0, QStringLiteral("*.txt")}, {0, QStringLiteral("*.TXT")}}};
    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), token);
    options.insert(QStringLiteral("modal"), true);
    options.insert(QStringLiteral("multiple"), false);
    options.insert(QStringLiteral("filters"), QVariant::fromValue(QList<PortalFilter>{text}));
    options.insert(QStringLiteral("current_filter"), QVariant::fromValue(text));

    QDBusMessage call = QDBusMessage::createMethodCall(PORTAL, PORTAL_PATH, CHOOSER, QStringLiteral("OpenFile"));
    call << QString() << title << options;
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            // No portal service, or no FileChooser backend behind it.
            stopListening();
            emit unavailable();
            return;
        }
        // Portals older than version 0.9 pick their own path; follow it.
        if (const QString path = reply.value().path(); path != requestPath_) listen(path);
    });
}

void FilePortal::listen(const QString& path) {
    stopListening();
    requestPath_ = path;
    QDBusConnection::sessionBus().connect(PORTAL, path, REQUEST, QStringLiteral("Response"), this,
                                          SLOT(response(uint, QVariantMap)));
}

void FilePortal::stopListening() {
    if (requestPath_.isEmpty()) return;
    QDBusConnection::sessionBus().disconnect(PORTAL, requestPath_, REQUEST, QStringLiteral("Response"), this,
                                             SLOT(response(uint, QVariantMap)));
    requestPath_.clear();
}

void FilePortal::response(uint code, const QVariantMap& results) {
    stopListening();
    if (auto path = pickedPath(code, results)) {
        read(*path);
    } else if (code == 1) {
        emit cancelled();
    } else if (code == 0) {
        emit failed(QStringLiteral("Couldn't open that file"));
    } else {
        emit unavailable();
    }
}

void FilePortal::read(const QString& path) {
    if (!reader_) reader_ = std::make_unique<services::Executor>(1);
    reader_->post([self = QPointer<FilePortal>(this), path] {
        QFile file(path);
        const bool ok = file.open(QIODevice::ReadOnly);
        const QString text = ok ? QString::fromUtf8(file.readAll()) : QString();
        QMetaObject::invokeMethod(qApp, [self, path, ok, text] {
            if (!self) return;
            if (ok) emit self->picked(nameOf(path), text);
            else emit self->failed(QStringLiteral("Couldn't read that file"));
        }, Qt::QueuedConnection);
    });
}

}  // namespace apollo::ui
