// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <QString>

namespace apollo::ui {

struct UiContext;

/// Server, user and password on black; Connect submits, Enter too; shows an error line and a busy state.
/// Port of login/LoginScreen. Fills its parent.
class LoginScreen : public QQuickItem {
    Q_OBJECT
public:
    LoginScreen(UiContext& ui, const QString& serverUrl, const QString& user, QQuickItem* parent = nullptr);
    void setError(const QString& error);
    void setBusy(bool busy);
signals:
    void submitted(const QString& serverUrl, const QString& user, const QString& password);
};

}  // namespace apollo::ui
