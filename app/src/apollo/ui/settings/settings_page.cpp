// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/settings/settings_page.hpp"

#include <algorithm>

#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/scene/scroll_view.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/settings/settings_rows.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace settings {

namespace {
constexpr double ROW_PAD_Y = 8;
constexpr double FIELD_GAP = 10;
constexpr double BUTTON_GAP = 12;
}  // namespace

/// Text fields sharing the width equally, then a button (the MusicBrainz and ListenBrainz connect rows).
class FieldRow : public QQuickItem {
public:
    FieldRow(UiContext& ui, const QStringList& placeholders, const QList<bool>& passwords, const QString& button,
             QQuickItem* parent = nullptr)
        : QQuickItem(parent) {
        for (qsizetype i = 0; i < placeholders.size(); ++i) fields.push_back(new TextField(ui, placeholders[i], passwords[i], this));
        this->button = new PillButton(ui, button, false, {}, this);
        setImplicitHeight(2 * ROW_PAD_Y + std::max(fields.front()->implicitHeight(), this->button->implicitHeight()));
    }

    void clear() {
        for (TextField* f : fields) f->setText({});
    }

    std::vector<TextField*> fields;
    PillButton* button;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        QQuickItem::geometryChange(next, previous);
        const double n = static_cast<double>(fields.size());
        const double buttonW = button->implicitWidth();
        const double fieldW = std::max(0.0, (next.width() - buttonW - n * FIELD_GAP) / n);
        const double mid = next.height() / 2;
        double x = 0;
        for (TextField* f : fields) {
            f->setPosition(QPointF(x, mid - f->implicitHeight() / 2));
            f->setSize(QSizeF(fieldW, f->implicitHeight()));
            x += fieldW + FIELD_GAP;
        }
        button->setPosition(QPointF(x, mid - button->implicitHeight() / 2));
        button->setSize(QSizeF(buttonW, button->implicitHeight()));
    }
};

/// The signed-in user over the server address, "Sign out" on the right.
class AccountRow : public QQuickItem {
public:
    AccountRow(UiContext& ui, QQuickItem* parent = nullptr) : QQuickItem(parent) {
        user = new Text(QString(), type::body(), colors::OnBg, this);
        server = new Text(QString(), type::num(), colors::OnBgMuted, this);
        signOut = new PillButton(ui, QStringLiteral("Sign out"), false, {}, this);
        signOut->setObjectName(QStringLiteral("signOut"));
        textH = user->implicitHeight() + server->implicitHeight();
        setImplicitHeight(2 * ROW_PAD_Y + std::max(textH, signOut->implicitHeight()));
    }

    Text* user;
    Text* server;
    PillButton* signOut;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        QQuickItem::geometryChange(next, previous);
        const double mid = next.height() / 2;
        const double textW = std::max(0.0, next.width() - signOut->implicitWidth() - BUTTON_GAP);
        user->setPosition(QPointF(0, mid - textH / 2));
        user->setWidth(textW);
        server->setPosition(QPointF(0, mid - textH / 2 + user->implicitHeight()));
        server->setWidth(textW);
        signOut->setPosition(QPointF(next.width() - signOut->implicitWidth(), mid - signOut->implicitHeight() / 2));
        signOut->setSize(QSizeF(signOut->implicitWidth(), signOut->implicitHeight()));
    }

private:
    double textH = 0;
};

/// "Title" over a wrapping detail with a button on the right (the import row).
class ActionRow : public QQuickItem {
public:
    ActionRow(UiContext& ui, const QString& title, const QString& detail, const QString& button, QQuickItem* parent = nullptr)
        : QQuickItem(parent) {
        title_ = new Text(title, type::body(), colors::OnBg, this);
        detail_ = new WrapText(detail, type::detail(), colors::OnBgMuted, this);
        this->button = new PillButton(ui, button, false, {}, this);
        QObject::connect(this->button, &QQuickItem::implicitWidthChanged, this, [this] { layout(); });
        layout();
    }

    PillButton* button;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        QQuickItem::geometryChange(next, previous);
        if (next.width() != previous.width()) layout();
    }

private:
    void layout() {
        const double buttonW = button->implicitWidth();
        const double textW = std::max(0.0, width() - buttonW - BUTTON_GAP);
        title_->setWidth(textW);
        detail_->setWidth(textW);
        const double textH = title_->implicitHeight() + detail_->implicitHeight();
        const double rowH = std::max(textH, button->implicitHeight());
        title_->setPosition(QPointF(0, ROW_PAD_Y + (rowH - textH) / 2));
        detail_->setPosition(QPointF(0, title_->y() + title_->implicitHeight()));
        button->setPosition(QPointF(width() - buttonW, ROW_PAD_Y + (rowH - button->implicitHeight()) / 2));
        button->setSize(QSizeF(buttonW, button->implicitHeight()));
        setImplicitHeight(rowH + 2 * ROW_PAD_Y);
    }

    Text* title_;
    WrapText* detail_;
};

}  // namespace settings

using namespace settings;

namespace {

// SettingsScreen sizes.
constexpr double MAX_WIDTH = 720;
constexpr double SECTION_TOP = 26;
constexpr double SECTION_BOTTOM = 6;
constexpr double LABEL_TOP = 10;
constexpr double LABEL_BOTTOM = 4;
constexpr double WARNING_TOP = 8;
constexpr double FORM_TITLE_TOP = 8;
constexpr double SYNC_TOP = 10;
constexpr double STATUS_TOP = 6;
constexpr double ABOUT_DETAIL_TOP = 4;
constexpr double BOTTOM_ROOM = 40;

const QString EXCLUSIVE_DETAIL = QStringLiteral(
    "Apollo takes the interface from PipeWire while it plays: no resampling, no system mixer. Other apps go quiet on "
    "it. Apollo's volume at 100% keeps every bit.");
const QString SHARED_DETAIL = QStringLiteral(
    "Shared through PipeWire so other apps keep playing. Bit-perfect only when system volume is 100% and PipeWire "
    "allows the track's rate.");

Text* section(Stack* column, const QString& title) {
    auto* text = new Text(title, type::section(), colors::OnBg);
    column->add(text, SECTION_TOP, SECTION_BOTTOM);
    return text;
}

void hairline(Stack* column) { column->add(new Hairline); }

QString trimmed(const QString& text) { return text.trimmed(); }

}  // namespace

SettingsPage::SettingsPage(UiContext& ui, SettingsSource& source, QQuickItem* parent)
    : Page(parent), ui_(ui), source_(source) {
    scroll_ = new ScrollView(this);
    scroll_->setGutter(metrics::GUTTER);
    column_ = new Stack(scroll_->content());
    column_->add(new PageHeader(ui_, QStringLiteral("Settings")));

    buildOutput();
    buildPlayback();
    buildAppearance();
    buildSync();
    buildServer();
    buildAbout();

    connect(column_, &QQuickItem::implicitHeightChanged, this, &SettingsPage::place);
    connect(this, &Page::chromeChanged, this, &SettingsPage::place);
    connect(&source_, &SettingsSource::changed, this, &SettingsPage::refresh);
    refresh();
    place();
    // As the old app, which lists the interfaces and checks PipeWire each time Settings is composed.
    source_.refreshOutput();
}

// Tearing down the column changes its height; by then this is no longer a SettingsPage to place.
SettingsPage::~SettingsPage() { column_->disconnect(this); }

void SettingsPage::buildOutput() {
    section(column_, QStringLiteral("Output"));
    bitPerfect_ = new ToggleRow(ui_, QStringLiteral("Bit-perfect"), EXCLUSIVE_DETAIL);
    bitPerfect_->setObjectName(QStringLiteral("bitPerfect"));
    connect(bitPerfect_, &ToggleRow::toggled, this, [this](bool on) { change([on](SettingsState& s) { s.exclusive = on; }); });
    column_->add(bitPerfect_);
    interfaceLabel_ = new Text(QStringLiteral("Interface"), type::detail(), colors::OnBgMuted);
    column_->add(interfaceLabel_, LABEL_TOP, LABEL_BOTTOM);
    devices_ = new Stack;
    column_->add(devices_);
    warnings_ = new Stack;
    column_->add(warnings_);
}

void SettingsPage::buildPlayback() {
    section(column_, QStringLiteral("Playback"));
    continuousPlay_ = new ToggleRow(ui_, QStringLiteral("Continuous play"),
                                    QStringLiteral("Keep adding similar songs when the queue runs out."));
    continuousPlay_->setObjectName(QStringLiteral("continuousPlay"));
    connect(continuousPlay_, &ToggleRow::toggled, this,
            [this](bool on) { change([on](SettingsState& s) { s.continuousPlay = on; }); });
    column_->add(continuousPlay_);
    hairline(column_);
    randomFallback_ = new ToggleRow(ui_, QStringLiteral("Random fallback"),
                                    QStringLiteral("When nothing similar is new, add random songs instead."));
    randomFallback_->setObjectName(QStringLiteral("randomFallback"));
    connect(randomFallback_, &ToggleRow::toggled, this,
            [this](bool on) { change([on](SettingsState& s) { s.randomFallback = on; }); });
    column_->add(randomFallback_);
}

void SettingsPage::buildAppearance() {
    section(column_, QStringLiteral("Appearance"));
    // Labels from AppShell ShellLayout, Player NowPlayingLayout and Glass GlassStyle, in enum order.
    shell_ = new SegmentRow(ui_, QStringLiteral("Navigation"), QStringLiteral("Tabs along the top, or icons down the side."),
                            {QStringLiteral("Top bar"), QStringLiteral("Side")});
    shell_->setObjectName(QStringLiteral("shellLayout"));
    connect(shell_, &SegmentRow::picked, this,
            [this](int i) { change([i](SettingsState& s) { s.shell = static_cast<ShellLayout>(i); }); });
    column_->add(shell_);
    hairline(column_);
    nowPlaying_ = new SegmentRow(
        ui_, QStringLiteral("Now Playing"),
        QStringLiteral("Controls on a glass card beside a queue panel, or open with the queue as tiles."),
        {QStringLiteral("Card"), QStringLiteral("Spread")});
    nowPlaying_->setObjectName(QStringLiteral("nowPlayingLayout"));
    connect(nowPlaying_, &SegmentRow::picked, this,
            [this](int i) { change([i](SettingsState& s) { s.nowPlaying = static_cast<NowPlayingLayout>(i); }); });
    column_->add(nowPlaying_);
    hairline(column_);
    glass_ = new SegmentRow(ui_, QStringLiteral("Glass"), QStringLiteral("How the floating panels look and move."),
                            {QStringLiteral("Frosted"), QStringLiteral("Balanced"), QStringLiteral("Liquid")});
    glass_->setObjectName(QStringLiteral("glassStyle"));
    connect(glass_, &SegmentRow::picked, this,
            [this](int i) { change([i](SettingsState& s) { s.glass = static_cast<GlassStyle>(i); }); });
    column_->add(glass_);
    hairline(column_);
    reduceMotion_ = new ToggleRow(ui_, QStringLiteral("Reduce motion"),
                                  QStringLiteral("Crossfade between screens instead of carrying cases and discs across."));
    reduceMotion_->setObjectName(QStringLiteral("reduceMotion"));
    connect(reduceMotion_, &ToggleRow::toggled, this,
            [this](bool on) { change([on](SettingsState& s) { s.reduceMotion = on; }); });
    column_->add(reduceMotion_);
}

void SettingsPage::buildSync() {
    section(column_, QStringLiteral("Sync"));

    // MusicBrainz: a switch and a disconnect link when connected, a sign-in form when not.
    mbOn_ = new ToggleRow(ui_, QStringLiteral("MusicBrainz ratings"), QString());
    mbOn_->setObjectName(QStringLiteral("mbOn"));
    connect(mbOn_, &ToggleRow::toggled, &source_, &SettingsSource::setMusicBrainzOn);
    column_->add(mbOn_);
    mbDisconnect_ = new TextLink(QStringLiteral("Disconnect MusicBrainz"));
    mbDisconnect_->setObjectName(QStringLiteral("mbDisconnect"));
    connect(mbDisconnect_, &Pressable::clicked, &source_, &SettingsSource::disconnectMusicBrainz);
    column_->add(mbDisconnect_, 0, 0, false);
    mbTitle_ = new Text(QStringLiteral("MusicBrainz ratings"), type::body(), colors::OnBg);
    column_->add(mbTitle_, FORM_TITLE_TOP);
    mbDetail_ = new WrapText(
        QStringLiteral("Album and song ratings go to your MusicBrainz account; only tagged files can be matched."),
        type::detail(), colors::OnBgMuted);
    column_->add(mbDetail_);
    mbForm_ = new FieldRow(ui_, {QStringLiteral("Username"), QStringLiteral("Password")}, {false, true},
                           QStringLiteral("Connect"));
    mbForm_->fields[0]->setObjectName(QStringLiteral("mbUser"));
    mbForm_->fields[1]->setObjectName(QStringLiteral("mbPassword"));
    mbForm_->button->setObjectName(QStringLiteral("mbConnect"));
    connect(mbForm_->button, &Pressable::clicked, this, [this] {
        const QString user = mbForm_->fields[0]->text();
        const QString password = mbForm_->fields[1]->text();
        if (!trimmed(user).isEmpty() && !password.isEmpty()) source_.connectMusicBrainz(trimmed(user), password);
    });
    column_->add(mbForm_);
    hairline(column_);

    // ListenBrainz: the same pattern with a user token.
    lbOn_ = new ToggleRow(ui_, QStringLiteral("ListenBrainz loves"),
                          QStringLiteral("Favourite songs are loved on ListenBrainz; un-favouriting clears the love."));
    lbOn_->setObjectName(QStringLiteral("lbOn"));
    connect(lbOn_, &ToggleRow::toggled, &source_, &SettingsSource::setListenBrainzOn);
    column_->add(lbOn_);
    lbDisconnect_ = new TextLink(QStringLiteral("Disconnect ListenBrainz"));
    lbDisconnect_->setObjectName(QStringLiteral("lbDisconnect"));
    connect(lbDisconnect_, &Pressable::clicked, &source_, &SettingsSource::disconnectListenBrainz);
    column_->add(lbDisconnect_, 0, 0, false);
    lbTitle_ = new Text(QStringLiteral("ListenBrainz loves"), type::body(), colors::OnBg);
    column_->add(lbTitle_, FORM_TITLE_TOP);
    lbDetail_ = new WrapText(QStringLiteral("Paste your user token from listenbrainz.org/settings."), type::detail(),
                             colors::OnBgMuted);
    column_->add(lbDetail_);
    lbForm_ = new FieldRow(ui_, {QStringLiteral("User token")}, {true}, QStringLiteral("Connect"));
    lbForm_->fields[0]->setObjectName(QStringLiteral("lbToken"));
    lbForm_->button->setObjectName(QStringLiteral("lbConnect"));
    connect(lbForm_->button, &Pressable::clicked, this, [this] {
        const QString token = trimmed(lbForm_->fields[0]->text());
        if (!token.isEmpty()) source_.connectListenBrainz(token);
    });
    column_->add(lbForm_);

    syncAll_ = new PillButton(ui_, QStringLiteral("Sync all now"), false);
    syncAll_->setObjectName(QStringLiteral("syncAll"));
    connect(syncAll_, &Pressable::clicked, this, [this] {
        if (!source_.brainz().busy) source_.syncAll();
    });
    column_->add(syncAll_, SYNC_TOP, 0, false);
    brainzStatus_ = new WrapText(QString(), type::detail(), colors::OnBgMuted);
    brainzStatus_->setObjectName(QStringLiteral("brainzStatus"));
    column_->add(brainzStatus_, STATUS_TOP);
}

void SettingsPage::buildServer() {
    section(column_, QStringLiteral("Server"));
    account_ = new AccountRow(ui_);
    connect(account_->signOut, &Pressable::clicked, &source_, &SettingsSource::signOut);
    column_->add(account_);
    // The C++ app's own addition: bring over what the old app had.
    hairline(column_);
    import_ = new ActionRow(ui_, QStringLiteral("Import from the old app"),
                            QStringLiteral("Copies its settings, EQ profiles, taste and caches over these. Anything "
                                           "replaced is backed up first."),
                            QStringLiteral("Import"));
    import_->button->setObjectName(QStringLiteral("import"));
    connect(import_->button, &Pressable::clicked, &source_, &SettingsSource::importFromLegacy);
    column_->add(import_);
    importStatus_ = new WrapText(QString(), type::detail(), colors::OnBgMuted);
    importStatus_->setObjectName(QStringLiteral("importStatus"));
    column_->add(importStatus_);
}

void SettingsPage::buildAbout() {
    Text* about = section(column_, QStringLiteral("About"));
    about->setObjectName(QStringLiteral("about"));
    column_->add(new WrapText(QStringLiteral("Apollo for Linux. Free software under the GNU AGPL v3.0; code from an earlier app "
                                             "and an earlier app stays under the GNU GPL v3.0."),
                              type::body(), colors::OnBg));
    column_->add(new WrapText(QStringLiteral("Based on an earlier app by upstream (github.com/upstream), itself based on "
                                             "an earlier app by upstream."),
                              type::detail(), colors::OnBgMuted),
                 ABOUT_DETAIL_TOP);
}

void SettingsPage::change(const std::function<void(SettingsState&)>& edit) {
    SettingsState next = source_.state();
    edit(next);
    source_.change(next);
}

void SettingsPage::refresh() {
    const SettingsState s = source_.state();

    bitPerfect_->setOn(s.exclusive);
    bitPerfect_->setDetail(s.exclusive ? EXCLUSIVE_DETAIL : SHARED_DETAIL);
    // The interface list only when there is a choice to make.
    const bool pickDevice = s.exclusive && s.devices.size() > 1;
    interfaceLabel_->setVisible(pickDevice);
    devices_->setVisible(pickDevice);
    if (s.devices != shownDevices_) {
        shownDevices_ = s.devices;
        devices_->clear();
        for (const OutputDevice& d : s.devices) {
            auto* row = new ChoiceRow(d.label);
            row->setObjectName(QStringLiteral("device:") + d.id);
            connect(row, &Pressable::clicked, this, [this, id = d.id] { change([id](SettingsState& st) { st.device = id; }); });
            devices_->add(row);
        }
    }
    for (QQuickItem* item : devices_->childItems()) {
        auto* row = static_cast<ChoiceRow*>(item);
        row->setSelected(row->objectName() == QStringLiteral("device:") + s.device);
    }
    if (s.warnings != shownWarnings_) {
        shownWarnings_ = s.warnings;
        warnings_->clear();
        for (const QString& w : s.warnings) warnings_->add(new WrapText(w, type::detail(), colors::Warning), WARNING_TOP);
    }
    warnings_->setVisible(!s.warnings.isEmpty());

    continuousPlay_->setOn(s.continuousPlay);
    randomFallback_->setOn(s.randomFallback);
    shell_->setSelected(static_cast<int>(s.shell));
    nowPlaying_->setSelected(static_cast<int>(s.nowPlaying));
    glass_->setSelected(static_cast<int>(s.glass));
    reduceMotion_->setOn(s.reduceMotion);

    account_->user->setText(s.user);
    account_->server->setText(s.serverUrl);

    const ImportState imported = source_.importState();
    import_->button->setText(imported.busy ? QStringLiteral("Importing…") : QStringLiteral("Import"));
    import_->button->setEnabled(!imported.busy);
    importStatus_->setText(imported.status.value_or(QString()));
    importStatus_->setVisible(imported.status.has_value());

    refreshBrainz();
}

void SettingsPage::refreshBrainz() {
    const BrainzSettings b = source_.brainz();
    const bool mbConnected = b.musicBrainzUser.has_value();
    mbOn_->setVisible(mbConnected);
    mbDisconnect_->setVisible(mbConnected);
    mbTitle_->setVisible(!mbConnected);
    mbDetail_->setVisible(!mbConnected);
    mbForm_->setVisible(!mbConnected);
    // A form that goes away forgets what was typed, as the the old app remember{} inside the branch does.
    if (mbConnected) mbForm_->clear();
    if (mbConnected) {
        mbOn_->setDetail(QStringLiteral("Signed in as %1. Album and song ratings go to MusicBrainz as you set them.")
                             .arg(*b.musicBrainzUser));
    }
    mbOn_->setOn(b.musicBrainzOn);

    lbOn_->setVisible(b.listenBrainzConnected);
    lbDisconnect_->setVisible(b.listenBrainzConnected);
    lbTitle_->setVisible(!b.listenBrainzConnected);
    lbDetail_->setVisible(!b.listenBrainzConnected);
    lbForm_->setVisible(!b.listenBrainzConnected);
    if (b.listenBrainzConnected) lbForm_->clear();
    lbOn_->setOn(b.listenBrainzOn);

    syncAll_->setVisible((mbConnected && b.musicBrainzOn) || (b.listenBrainzConnected && b.listenBrainzOn));
    syncAll_->setText(b.busy ? QStringLiteral("Syncing…") : QStringLiteral("Sync all now"));
    brainzStatus_->setText(b.status.value_or(QString()));
    brainzStatus_->setVisible(b.status.has_value());
}

bool SettingsPage::pageKey(int key) { return scroll_->scrollKey(key); }

void SettingsPage::geometryChange(const QRectF& next, const QRectF& previous) {
    Page::geometryChange(next, previous);
    if (next.size() != previous.size()) place();
}

void SettingsPage::place() {
    scroll_->setPosition(QPointF(0, 0));
    scroll_->setSize(size());
    scroll_->setPadding(chromeTop(), BOTTOM_ROOM + chromeBottom());
    column_->setWidth(std::min(MAX_WIDTH, std::max(0.0, width() - 2 * metrics::GUTTER)));
    scroll_->setContentHeight(column_->implicitHeight());
}

}  // namespace apollo::ui
