// SPDX-License-Identifier: AGPL-3.0-or-later
// Debug driver check: three buttons that change colour and count clicks, a key readout and a wheel-driven bar,
// so a cmd batch visibly drives clicks, hover, keys, typing and the wheel.
// Usage: APOLLO_DEBUG_DIR=<dir> apollo-demo-debug [--quit-when-done]
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QQuickWindow>
#include <QTimer>
#include <QWheelEvent>
#include <algorithm>
#include <array>
#include <clocale>

#include "apollo/ui/debug/debug_driver.hpp"
#include "apollo/ui/scene/pressable.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/theme/theme.hpp"

using namespace apollo::ui;

namespace {

const std::array<QColor, 4> palette{colors::Surface3, QColor(0xE0, 0x40, 0x40), QColor(0x40, 0xB0, 0x60),
                                    QColor(0x40, 0x70, 0xE0)};

class DemoButton : public Pressable {
public:
    DemoButton(const QString& name, QQuickItem* parent) : Pressable(parent), name_(name) {
        fill_ = new RoundedRect(this);
        fill_->setRadius(14);
        label_ = new Text(name, type::body(), colors::OnBg, this);
        label_->setPosition(QPointF(20, 26));
        connect(this, &Pressable::clicked, this, [this] {
            ++clicks_;
            label_->setText(QStringLiteral("%1 · %2 clicks").arg(name_).arg(clicks_));
            restyle();
        });
        connect(this, &Pressable::hoveredChanged, this, [this] { restyle(); });
        connect(this, &Pressable::pressedChanged, this, [this] { restyle(); });
        restyle();
    }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        Pressable::geometryChange(next, previous);
        fill_->setSize(next.size());
    }

private:
    void restyle() {
        fill_->setColor(pressed() ? palette[clicks_ % palette.size()].lighter(130) : palette[clicks_ % palette.size()]);
        fill_->setBorder(hovered() ? colors::OnBg : colors::Outline, hovered() ? 3 : 1);
    }

    QString name_;
    int clicks_ = 0;
    RoundedRect* fill_;
    Text* label_;
};

/// Takes keyboard focus and the wheel for the whole window: shows the last key and moves a bar with the wheel.
class Readout : public QQuickItem {
public:
    explicit Readout(QQuickItem* parent) : QQuickItem(parent) {
        keyText_ = new Text(QStringLiteral("last key: none"), type::title(), colors::OnBg, this);
        keyText_->setPosition(QPointF(40, 200));
        typedText_ = new Text(QStringLiteral("typed: "), type::title(), colors::OnBgMuted, this);
        typedText_->setPosition(QPointF(40, 250));
        track_ = new RoundedRect(this);
        track_->setColor(colors::Surface2);
        track_->setRadius(6);
        track_->setPosition(QPointF(40, 320));
        track_->setSize(QSizeF(640, 12));
        knob_ = new RoundedRect(this);
        knob_->setColor(colors::Warning);
        knob_->setRadius(10);
        knob_->setSize(QSizeF(20, 20));
        wheelText_ = new Text(QStringLiteral("wheel: 0 notches"), type::detail(), colors::OnBgMuted, this);
        wheelText_->setPosition(QPointF(40, 350));
        placeKnob();
    }

protected:
    void keyPressEvent(QKeyEvent* e) override {
        QString name = QKeySequence(e->key() | e->modifiers()).toString();
        if (name.isEmpty()) name = QStringLiteral("0x%1").arg(e->key(), 0, 16);
        keyText_->setText(QStringLiteral("last key: %1").arg(name));
        if (!e->text().isEmpty() && e->text()[0].isPrint() && !(e->modifiers() & Qt::ControlModifier)) {
            typed_ += e->text();
            typedText_->setText(QStringLiteral("typed: %1").arg(typed_));
        }
    }
    void wheelEvent(QWheelEvent* e) override {
        notches_ -= e->angleDelta().y() / 120;
        wheelText_->setText(QStringLiteral("wheel: %1 notches").arg(notches_));
        placeKnob();
    }

private:
    void placeKnob() { knob_->setPosition(QPointF(40 + 310 + std::clamp(notches_, -15, 15) * 20, 316)); }

    Text* keyText_;
    Text* typedText_;
    Text* wheelText_;
    RoundedRect* track_;
    RoundedRect* knob_;
    QString typed_;
    int notches_ = 0;
};

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    type::loadFonts();

    QQuickWindow window;
    window.setTitle("Apollo dev");
    window.setColor(colors::Bg);
    window.resize(760, 420);
    auto* readout = new Readout(window.contentItem());
    readout->setSize(QSizeF(760, 420));
    readout->setFocus(true);
    const std::array<const char*, 3> names{"One", "Two", "Three"};
    for (std::size_t i = 0; i < names.size(); ++i) {
        auto* b = new DemoButton(QString::fromLatin1(names[i]), window.contentItem());
        b->setPosition(QPointF(40 + static_cast<double>(i) * 230, 60));
        b->setSize(QSizeF(210, 72));
    }

    DebugDriver* driver = DebugDriver::fromEnvironment(window, &app);
    if (driver && app.arguments().contains(QStringLiteral("--quit-when-done"))) {
        const QString done = QDir(qEnvironmentVariable("APOLLO_DEBUG_DIR")).filePath(QStringLiteral("done"));
        QFile::remove(done);
        auto* watch = new QTimer(&app);
        QObject::connect(watch, &QTimer::timeout, &app, [&app, done] {
            if (QFile::exists(done)) app.quit();
        });
        watch->start(100);
    }

    window.show();
    return app.exec();
}
