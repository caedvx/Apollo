// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/library/dialog.hpp"

#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QQuickWindow>
#include <algorithm>
#include <cmath>
#include <memory>

#include "apollo/ui/anim/tween.hpp"
#include "apollo/ui/context.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/glass/glass.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/scene/icon.hpp"
#include "apollo/ui/scene/pressable.hpp"
#include "apollo/ui/scene/rounded_rect.hpp"
#include "apollo/ui/scene/scroll_view.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// Material 3 AlertDialog: 28 corners, 24 padding, 16 under the title, 24 above the buttons, 8 between them; the
// scrim is the theme's (black) at 32 %.
constexpr double PANEL_RADIUS = 28;
constexpr double PAD = 24;
constexpr double TITLE_GAP = 16;
constexpr double BUTTONS_GAP = 24;
constexpr double BUTTON_SPACING = 8;
constexpr double SCRIM_ALPHA = 0.32;
constexpr double EDGE = 16;

// LibraryWidgets AddToPlaylistDialog: list at most 320 high, rows padded 10 with an 18 px icon and the name
// 10 after it; 10 between the list and the new-playlist row, 8 between its field and button.
constexpr double LIST_MAX = 320;
constexpr double ROW_PAD = 10;
constexpr double ROW_ICON = 18;
constexpr double ROW_TEXT_GAP = 10;
constexpr double SECTION_GAP = 10;
constexpr double FIELD_GAP = 8;

constexpr double NAME_WIDTH = 360;
constexpr double ADD_WIDTH = 420;

double lineHeight(const QFont& font) { return std::ceil(QFontMetricsF(font).height()); }

/// A playlist in the add-to-playlist list; clicked() picks it.
class PlaylistChoice : public Pressable {
public:
    PlaylistChoice(const Playlist& playlist, double width, QQuickItem* parent) : Pressable(parent) {
        new HoverBackground(this);
        const double height = ROW_PAD * 2 + std::max(ROW_ICON, lineHeight(type::body()));
        auto* icon = new Icon(QStringLiteral("playlist_add"), colors::OnBgMuted, ROW_ICON, this);
        icon->setPosition(QPointF(ROW_PAD, (height - ROW_ICON) / 2));
        auto* count = new Text(QString::number(playlist.songCount), type::num(), colors::OnBgMuted, this);
        count->setPosition(QPointF(width - ROW_PAD - count->implicitWidth(), (height - count->implicitHeight()) / 2));
        const double nameX = ROW_PAD + ROW_ICON + ROW_TEXT_GAP;
        auto* name = new Text(QString::fromStdString(playlist.name), type::body(), colors::OnBg, this);
        name->setPosition(QPointF(nameX, (height - name->implicitHeight()) / 2));
        name->setWidth(std::max(0.0, count->x() - ROW_TEXT_GAP - nameX));
        setSize(QSizeF(width, height));
    }
};

}  // namespace

// --- Dialog ---

Dialog* Dialog::open(UiContext& ui, QQuickItem* anchor, const QString& title, double width) {
    if (!anchor || !anchor->window()) return nullptr;
    return new Dialog(ui, anchor->window()->contentItem(), title, width);
}

Dialog::Dialog(UiContext& ui, QQuickItem* root, const QString& title, double width)
    : QQuickItem(root), ui_(ui), width_(width) {
    setZ(1000);
    setAcceptedMouseButtons(Qt::AllButtons);
    // Hover is taken here too, so rows under the scrim don't light up.
    setAcceptHoverEvents(true);
    setFlag(ItemIsFocusScope);

    scrim_ = new RoundedRect(this);
    scrim_->setColor(QColor::fromRgbF(0, 0, 0, SCRIM_ALPHA));
    panel_ = new Glass(ui.chrome, ui.glass, GlassKind::DensePanel, PANEL_RADIUS, this);
    title_ = new Text(title, type::title(), colors::OnBg, panel_);
    body_ = new QQuickItem(panel_);
    buttons_ = new QQuickItem(panel_);
    // Sized once the parts exist: every size change lays them out.
    setSize(root->size());
    connect(root, &QQuickItem::widthChanged, this, [this, root] { setWidth(root->width()); });
    connect(root, &QQuickItem::heightChanged, this, [this, root] { setHeight(root->height()); });

    setOpacity(0);
    shown_ = new Tween(0, [this](double v) {
        setOpacity(v);
        if (closing_ && v <= 0) deleteLater();
    }, this);
    shown_->to(1, motion::QUICK);
    relayout();
    forceActiveFocus(Qt::PopupFocusReason);
}

PillButton* Dialog::addButton(const QString& text, bool primary) {
    auto* button = new PillButton(ui_, text, primary, QString(), buttons_);
    relayout();
    return button;
}

QString Dialog::title() const { return title_->text(); }

QRectF Dialog::panelRect() const { return QRectF(panel_->position(), panel_->size()); }

void Dialog::relayout() {
    scrim_->setSize(size());
    const double inner = width_ - 2 * PAD;
    title_->setPosition(QPointF(PAD, PAD));
    title_->setWidth(inner);
    // A dialog with nothing but a question goes straight from the title to the buttons.
    double y = PAD + title_->implicitHeight() + (body_->height() > 0 ? TITLE_GAP : 0);
    body_->setPosition(QPointF(PAD, y));
    body_->setWidth(inner);
    y += body_->height();

    // Buttons from the right edge leftwards keep their order: the last added sits furthest right.
    double buttonsW = 0;
    double buttonsH = 0;
    for (QQuickItem* button : buttons_->childItems()) {
        button->setX(buttonsW);
        buttonsW += button->implicitWidth() + BUTTON_SPACING;
        buttonsH = std::max(buttonsH, button->implicitHeight());
    }
    buttonsW = std::max(0.0, buttonsW - BUTTON_SPACING);
    if (buttonsH > 0) {
        y += BUTTONS_GAP;
        buttons_->setPosition(QPointF(width_ - PAD - buttonsW, y));
        buttons_->setSize(QSizeF(buttonsW, buttonsH));
        y += buttonsH;
    }
    const QSizeF panel(width_, y + PAD);
    panel_->setSize(panel);
    panel_->setPosition(QPointF(std::round(std::max(EDGE, (width() - panel.width()) / 2)),
                                std::round(std::max(EDGE, (height() - panel.height()) / 2))));
}

void Dialog::close() {
    if (closing_) return;
    closing_ = true;
    setEnabled(false);
    emit closed();
    shown_->to(0, motion::FADE_OUT_FAST);
}

void Dialog::mousePressEvent(QMouseEvent* event) {
    if (!panelRect().contains(event->position())) close();
    event->accept();
}

void Dialog::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        close();
        event->accept();
        return;
    }
    // Nothing behind a dialog reacts to keys while it is open.
    event->accept();
}

void Dialog::geometryChange(const QRectF& next, const QRectF& previous) {
    QQuickItem::geometryChange(next, previous);
    if (next.size() != previous.size()) relayout();
}

// --- The two dialogs ---

Dialog* openNameDialog(UiContext& ui, QQuickItem* anchor, const QString& title, const QString& action,
                       const QString& initial, std::function<void(const QString& name)> done) {
    Dialog* dialog = Dialog::open(ui, anchor, title, NAME_WIDTH);
    if (!dialog) return nullptr;
    auto* field = new TextField(ui, QStringLiteral("Name"), false, dialog->body());
    field->setObjectName(QStringLiteral("nameField"));
    field->setText(initial);
    field->setWidth(dialog->body()->width());
    dialog->body()->setHeight(field->implicitHeight());
    PillButton* cancel = dialog->addButton(QStringLiteral("Cancel"), false);
    PillButton* confirm = dialog->addButton(action, true);
    confirm->setObjectName(QStringLiteral("nameConfirm"));
    QObject::connect(cancel, &Pressable::clicked, dialog, &Dialog::close);
    auto submit = [dialog, field, done = std::move(done)] {
        const QString name = field->text().trimmed();
        if (name.isEmpty() || dialog->closing()) return;
        dialog->close();
        done(name);
    };
    QObject::connect(confirm, &Pressable::clicked, dialog, submit);
    QObject::connect(field, &TextField::submitted, dialog, submit);
    field->focusField();
    return dialog;
}

QString addToPlaylistTitle(std::size_t songs) {
    return songs == 1 ? QStringLiteral("Add to playlist") : QStringLiteral("Add %1 songs to playlist").arg(songs);
}

Dialog* openAddToPlaylist(PageEnv& env, QQuickItem* anchor, std::vector<std::string> songIds) {
    Dialog* dialog = Dialog::open(env.ui, anchor, addToPlaylistTitle(songIds.size()), ADD_WIDTH);
    if (!dialog) return nullptr;
    QQuickItem* body = dialog->body();
    const double width = body->width();

    auto* list = new ScrollView(body);
    list->setWidth(width);
    list->setHeight(0);

    // The new-playlist row under the list: a field and Create.
    auto* row = new QQuickItem(body);
    auto* create = new PillButton(env.ui, QStringLiteral("Create"), true, QString(), row);
    auto* field = new TextField(env.ui, QStringLiteral("New playlist name"), false, row);
    field->setObjectName(QStringLiteral("newPlaylistName"));
    create->setObjectName(QStringLiteral("createPlaylist"));
    field->setWidth(std::max(0.0, width - FIELD_GAP - create->implicitWidth()));
    create->setPosition(QPointF(field->width() + FIELD_GAP, std::round((field->implicitHeight() - create->implicitHeight()) / 2)));
    row->setSize(QSizeF(width, field->implicitHeight()));

    auto place = [dialog, list, row] {
        row->setY(list->height() > 0 ? list->height() + SECTION_GAP : 0);
        dialog->body()->setHeight(row->y() + row->height());
        dialog->relayout();
    };
    place();

    PillButton* cancel = dialog->addButton(QStringLiteral("Cancel"), false);
    QObject::connect(cancel, &Pressable::clicked, dialog, &Dialog::close);

    auto ids = std::make_shared<std::vector<std::string>>(std::move(songIds));
    auto makeNew = [&env, dialog, field, ids] {
        const QString name = field->text().trimmed();
        if (name.isEmpty() || dialog->closing()) return;
        env.library.createPlaylist(name, *ids);
        dialog->close();
    };
    QObject::connect(create, &Pressable::clicked, dialog, makeNew);
    QObject::connect(field, &TextField::submitted, dialog, makeNew);

    env.library.playlists(dialog, [&env, dialog, list, ids, place](const std::vector<Playlist>& playlists) {
        double y = 0;
        const double rowWidth = list->content()->width();
        for (const Playlist& playlist : playlists) {
            auto* choice = new PlaylistChoice(playlist, rowWidth, list->content());
            choice->setObjectName(QStringLiteral("choice:") + QString::fromStdString(playlist.id));
            choice->setY(y);
            y += choice->height();
            QObject::connect(choice, &Pressable::clicked, dialog, [&env, dialog, playlist, ids] {
                if (dialog->closing()) return;
                env.library.addToPlaylist(playlist, *ids);
                dialog->close();
            });
        }
        list->setContentHeight(y);
        list->setHeight(std::min(y, LIST_MAX));
        place();
    });
    return dialog;
}

}  // namespace apollo::ui
