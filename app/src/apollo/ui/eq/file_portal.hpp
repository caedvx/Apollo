// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>
#include <memory>
#include <optional>

namespace apollo::services {
class Executor;
}

namespace apollo::ui {

/// Picks a text file through the XDG desktop portal (org.freedesktop.portal.FileChooser over D-Bus), the way
/// sandboxed and Wayland apps open files without a widget toolkit; the old app used AWT's FileDialog. The file is
/// read on a worker thread. Without a portal (no D-Bus, no FileChooser backend) it says `unavailable` and the page
/// falls back to pasting.
class FilePortal : public QObject {
    Q_OBJECT

public:
    explicit FilePortal(QObject* parent = nullptr);
    ~FilePortal() override;

    /// Asks the portal for one ".txt" file. Answers later with exactly one of the signals below.
    void open(const QString& title);
    bool busy() const { return !requestPath_.isEmpty(); }

    /// The request object the portal will answer on, as the spec defines it: the caller's unique bus name without
    /// the ':' and with '.' as '_', then the token.
    static QString requestPath(const QString& uniqueName, const QString& token);
    /// The local path of the file in a Response's results, if the user picked one (response 0) that is a local file.
    static std::optional<QString> pickedPath(uint response, const QVariantMap& results);
    /// "HD600 ParametricEQ" for ".../HD600 ParametricEQ.txt": the file name before its last '.'.
    static QString nameOf(const QString& path);

signals:
    /// `name` is the file name without its extension, `text` its contents (UTF-8).
    void picked(const QString& name, const QString& text);
    void cancelled();
    void unavailable();
    /// The file was picked but couldn't be read.
    void failed(const QString& message);

private slots:
    void response(uint code, const QVariantMap& results);

private:
    void listen(const QString& path);
    void stopListening();
    void read(const QString& path);

    QString requestPath_;
    std::unique_ptr<services::Executor> reader_;
};

}  // namespace apollo::ui
