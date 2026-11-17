// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <QString>
#include <array>

namespace apollo::ui {

struct UiContext;
class PillButton;
class RoundedRect;
class Text;
class TextField;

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

protected:
    void itemChange(ItemChange change, const ItemChangeData& data) override;
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void submit();
    void refreshButton();
    void layout();
    void followParent();

    RoundedRect* ground_;
    Text* title_;
    Text* subtitle_;
    TextField* url_;
    TextField* user_;
    TextField* password_;
    Text* error_;
    PillButton* button_;
    std::array<TextField*, 3> fields_;
    // What the fields hold, kept from their edited() signals (the the old app screen's remembered state).
    QString urlText_;
    QString userText_;
    QString passwordText_;
    bool busy_ = false;
    QMetaObject::Connection parentWidth_;
    QMetaObject::Connection parentHeight_;
};

}  // namespace apollo::ui
