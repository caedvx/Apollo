// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/eq/eq_page.hpp"

#include <algorithm>
#include <utility>

#include "apollo/eq/biquad.hpp"
#include "apollo/services/api/player_actions.hpp"
#include "apollo/services/eq/eq_controller.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/eq/eq_dialogs.hpp"
#include "apollo/ui/eq/eq_graph.hpp"
#include "apollo/ui/eq/eq_math.hpp"
#include "apollo/ui/eq/eq_rows.hpp"
#include "apollo/ui/eq/file_portal.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/scene/scroll_view.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {
// Equalizer page layout, in px.
constexpr double LEFT_W = 250;
constexpr double COLUMN_GAP = 28;
constexpr double BOTTOM = 20;
constexpr double SECTION_GAP = 8;
constexpr double BUTTONS_TOP = 10;
constexpr double BUTTON_GAP = 8;
constexpr double TOGGLE_GAP = 10;
constexpr double EDITOR_GAP = 14;
constexpr double TITLE_ROW_GAP = 8;
constexpr double PREAMP_GAP = 12;
constexpr double PREAMP_LABEL_W = 64;
constexpr double PREAMP_BOX_W = 96;
constexpr double AUTO_SPACER = 8;
constexpr double COLUMNS_INDENT = 36;
constexpr double ADD_TOP = 6;
/// How often a dragged handle is saved (and heard) while it moves; the last position is saved on release.
constexpr int DRAG_SAVE_MS = 100;

QString qs(const std::string& s) { return QString::fromStdString(s); }

std::optional<std::string> idOf(const std::optional<EqProfile>& p) {
    return p ? std::optional<std::string>(p->id) : std::nullopt;
}
}  // namespace

EqPage::EqPage(PageEnv& env, QQuickItem* parent) : Page(parent), env_(env) {
    header_ = new PageHeader(env_.ui, QStringLiteral("Equalizer"), QString(), this);
    toggle_ = new QQuickItem(this);
    state_ = new Text(QString(), type::num(), colors::OnBgMuted, toggle_);
    enable_ = new Switch(env_.ui, toggle_);
    connect(enable_, &Switch::toggled, this, [this](bool on) {
        if (env_.eq) env_.eq->setEnabled(on);
    });

    // Left: which profile this output uses.
    section_ = new Text(QStringLiteral("For this output"), type::section(), colors::OnBg, this);
    noneRow_ = new ProfileRow(this);
    noneRow_->setLabel(QStringLiteral("None"));
    connect(noneRow_, &Pressable::clicked, this, [this] {
        if (env_.eq) env_.eq->bindToCurrentOutput(std::nullopt);
    });
    list_ = new ScrollView(this);
    paste_ = new PillButton(env_.ui, QStringLiteral("Paste"), false, QStringLiteral("content_paste"), this);
    openFile_ = new PillButton(env_.ui, QStringLiteral("Open file"), false, QStringLiteral("file_open"), this);
    connect(paste_, &Pressable::clicked, this, &EqPage::openPasteDialog);
    connect(openFile_, &Pressable::clicked, this, &EqPage::openFilePicker);

    // Right: the profile being edited.
    empty_ = new Text(QStringLiteral("Paste or open a squig.link / AutoEq export to start."), type::body(),
                      colors::OnBgMuted, this);
    editor_ = new QQuickItem(this);
    name_ = new Text(QString(), type::title(), colors::OnBg, editor_);
    ears_ = new Segmented(env_.ui, {QStringLiteral("Left"), QStringLiteral("Right")}, editor_);
    connect(ears_, &Segmented::selected, this, [this](int i) { setEar(i == 0 ? Ear::Left : Ear::Right); });
    join_ = new PillButton(env_.ui, QStringLiteral("Join ears"), false, {}, editor_);
    split_ = new PillButton(env_.ui, QStringLiteral("Split ears"), false, {}, editor_);
    connect(join_, &Pressable::clicked, this, &EqPage::joinEars);
    connect(split_, &Pressable::clicked, this, &EqPage::splitEars);

    graph_ = new EqGraph(editor_);
    connect(graph_, &EqGraph::filterDragged, this, [this](int i, const EqFilter& f) {
        const EqChannel* ch = channel();
        if (!ch || i < 0 || i >= static_cast<int>(ch->filters.size())) return;
        EqChannel next = *ch;
        next.filters[static_cast<std::size_t>(i)] = f;
        write(next, true);
    });
    connect(graph_, &EqGraph::dragFinished, this, &EqPage::flushDrag);
    dragSave_.setSingleShot(true);
    dragSave_.setInterval(DRAG_SAVE_MS);
    connect(&dragSave_, &QTimer::timeout, this, [this] {
        if (!std::exchange(dragPending_, false) || !preview_) return;
        save(*preview_);
        dragSave_.start();
    });

    preampLabel_ = new Text(QStringLiteral("Preamp"), type::body(), colors::OnBg, editor_);
    autoValue_ = new Text(QString(), type::num(), colors::OnBg, editor_);
    preampBox_ = new NumberBox(env_.ui, QStringLiteral("dB"), editor_);
    connect(preampBox_, &NumberBox::valueEdited, this, &EqPage::setPreamp);
    autoSwitch_ = new Switch(env_.ui, editor_);
    connect(autoSwitch_, &Switch::toggled, this, [this](bool on) {
        if (env_.eq) env_.eq->setAutoPreamp(on);
    });
    autoNote_ = new Text(QStringLiteral("Auto: never clips"), type::detail(), colors::OnBgMuted, editor_);
    for (const char* column : {"", "Type", "Freq", "Gain", "Q"}) {
        columns_.push_back(new Text(QString::fromLatin1(column), type::label(), colors::OnBgMuted, editor_));
    }
    filters_ = new ScrollView(editor_);
    add_ = new PillButton(env_.ui, QString(), false, QStringLiteral("add"), filters_->content());
    connect(add_, &Pressable::clicked, this, &EqPage::addFilter);

    rate_ = sampleRate();
    connect(&env_.player, &services::PlayerActions::stateChanged, this, [this] {
        if (int rate = sampleRate(); rate != rate_) {
            rate_ = rate;
            renderEditor();
        }
    });
    if (services::EqController* eq = env_.eq) {
        connect(eq, &services::EqController::profilesChanged, this, &EqPage::render);
        connect(eq, &services::EqController::activeChanged, this, &EqPage::render);
        connect(eq, &services::EqController::enabledChanged, this, &EqPage::render);
        connect(eq, &services::EqController::autoPreampChanged, this, &EqPage::render);
        connect(eq, &services::EqController::outputIdChanged, this, &EqPage::render);
    }
    connect(this, &Page::chromeChanged, this, &QQuickItem::polish);
    render();
}

int EqPage::sampleRate() const {
    const services::PlayerState state = env_.player.state();
    if (state.path && state.path->fileRate) return *state.path->fileRate;
    return eq_math::DEFAULT_RATE;
}

const EqProfile* EqPage::editing() const {
    if (preview_) return &*preview_;
    if (!env_.eq) return nullptr;
    const std::optional<std::string> want = editingId_ ? editingId_ : idOf(env_.eq->active());
    if (!want) return nullptr;
    const auto& profiles = env_.eq->profiles();
    auto it = std::ranges::find(profiles, *want, &EqProfile::id);
    return it == profiles.end() ? nullptr : &*it;
}

const EqChannel* EqPage::channel() const {
    const EqProfile* p = editing();
    if (!p) return nullptr;
    return ear_ == Ear::Right && p->right ? &*p->right : &p->left;
}

QString EqPage::preampText() const { return autoValue_->isVisible() ? autoValue_->text() : QString(); }

void EqPage::setEar(Ear ear) {
    ear_ = ear;
    renderEditor();
}

// --- The profile list ---

void EqPage::pick(const std::string& id) {
    editingId_ = id;
    if (env_.eq) env_.eq->bindToCurrentOutput(id);
    render();
}

void EqPage::edit(const std::string& id) {
    editingId_ = id;
    render();
}

bool EqPage::importText(const QString& name, const QString& text) {
    if (!env_.eq) return false;
    auto imported = env_.eq->importText(text.toStdString(), name.toStdString());
    if (!imported) return false;
    editingId_ = imported->id;
    render();
    return true;
}

void EqPage::openPasteDialog() {
    ImportDialog::open(env_.ui, this, [self = QPointer<EqPage>(this)](const QString& name, const QString& text) {
        return self && self->importText(eq_math::importName(name, text), text);
    });
}

void EqPage::openFilePicker() {
    if (!portal_) {
        portal_ = new FilePortal(this);
        connect(portal_, &FilePortal::picked, this, [this](const QString& name, const QString& text) {
            if (!importText(name, text)) env_.notice(QStringLiteral("That file isn't an AutoEq or squig.link export"));
        });
        connect(portal_, &FilePortal::unavailable, this, &EqPage::openPasteDialog);
        connect(portal_, &FilePortal::failed, this, [this](const QString& message) { env_.notice(message); });
    }
    portal_->open(QStringLiteral("Import EQ profile"));
}

void EqPage::openMenu(const std::string& id, QPointF scenePos) {
    const auto& profiles = env_.eq ? env_.eq->profiles() : std::vector<EqProfile>{};
    auto it = std::ranges::find(profiles, id, &EqProfile::id);
    if (it == profiles.end()) return;
    const QString name = qs(it->name);
    QPointer<EqPage> self(this);
    std::vector<MenuEntry> entries{
        {{}, QStringLiteral("Edit"), [self, id] { if (self) self->edit(id); }},
        {{}, QStringLiteral("Rename"), [self, id, name] {
             if (!self) return;
             RenameDialog::open(self->env_.ui, self, name, [self, id](const QString& next) {
                 if (self && self->env_.eq) self->env_.eq->rename(id, next.toStdString());
             });
         }},
        {{}, QStringLiteral("Duplicate"), [self, id] { if (self && self->env_.eq) self->env_.eq->duplicate(id); }},
        {{}, QStringLiteral("Use when no output binding"), [self, id] {
             if (self && self->env_.eq) self->env_.eq->setDefault(id);
         }},
        {{}, QStringLiteral("Delete"), [self, id] {
             if (!self || !self->env_.eq) return;
             if (self->editingId_ == id) self->editingId_.reset();
             self->env_.eq->remove(id);
             self->render();
         }},
    };
    ContextMenu::open(env_.ui, this, scenePos, std::move(entries));
}

// --- Edits ---

void EqPage::write(const EqChannel& channel, bool dragging) {
    const EqProfile* current = editing();
    if (!current) return;
    EqProfile next = *current;
    if (ear_ == Ear::Right && next.right) next.right = channel;
    else next.left = channel;
    if (!dragging) {
        preview_.reset();
        save(next);
        return;
    }
    preview_ = next;
    renderEditor();
    if (dragSave_.isActive()) {
        dragPending_ = true;
    } else {
        save(next);
        dragSave_.start();
    }
}

void EqPage::save(const EqProfile& profile) {
    if (env_.eq) env_.eq->update(profile);
}

void EqPage::flushDrag() {
    dragSave_.stop();
    if (!preview_) return;
    const EqProfile last = *std::exchange(preview_, std::nullopt);
    if (std::exchange(dragPending_, false)) save(last);
    render();
}

void EqPage::setFilter(int index, const EqFilter& filter) {
    const EqChannel* ch = channel();
    if (!ch || index < 0 || index >= static_cast<int>(ch->filters.size())) return;
    EqChannel next = *ch;
    next.filters[static_cast<std::size_t>(index)] = filter;
    write(next);
}

void EqPage::removeFilter(int index) {
    const EqChannel* ch = channel();
    if (!ch || index < 0 || index >= static_cast<int>(ch->filters.size())) return;
    EqChannel next = *ch;
    next.filters.erase(next.filters.begin() + index);
    write(next);
}

void EqPage::addFilter() {
    const EqChannel* ch = channel();
    if (!ch || static_cast<int>(ch->filters.size()) >= EqProfile::MAX_FILTERS) return;
    EqChannel next = *ch;
    next.filters.push_back(eq_math::newFilter());
    write(next);
}

void EqPage::setPreamp(double db) {
    const EqChannel* ch = channel();
    if (!ch) return;
    EqChannel next = *ch;
    next.preampDb = db;
    write(next);
}

void EqPage::splitEars() {
    const EqProfile* p = editing();
    if (!p) return;
    EqProfile next = *p;
    next.right = next.left;
    save(next);
}

void EqPage::joinEars() {
    const EqProfile* p = editing();
    if (!p) return;
    ear_ = Ear::Left;
    EqProfile next = *p;
    next.right.reset();
    save(next);
}

// --- Showing the state ---

void EqPage::render() {
    services::EqController* eq = env_.eq;
    subtitle_ = QStringLiteral("Output: ") + eq_math::outputLabel(eq ? eq->outputId() : std::optional<std::string>());
    header_->setSubtitle(subtitle_);
    const bool on = eq && eq->enabled();
    state_->setText(on ? QStringLiteral("On") : QStringLiteral("Off · bit-perfect"));
    enable_->setChecked(on);
    renderProfiles();
    renderEditor();
}

void EqPage::renderProfiles() {
    static const std::vector<EqProfile> none;
    const std::vector<EqProfile>& profiles = env_.eq ? env_.eq->profiles() : none;
    const std::optional<std::string> active = env_.eq ? idOf(env_.eq->active()) : std::nullopt;
    const EqProfile* edited = editing();

    noneRow_->setSelected(!active);
    // Rows are reused by position; only the count changes them.
    while (profileRows_.size() > profiles.size()) {
        delete profileRows_.back();
        profileRows_.pop_back();
    }
    while (profileRows_.size() < profiles.size()) {
        auto* row = new ProfileRow(list_->content());
        row->setProperty("index", static_cast<int>(profileRows_.size()));
        auto idAt = [this, row]() -> std::optional<std::string> {
            const int i = row->property("index").toInt();
            if (!env_.eq || i >= static_cast<int>(env_.eq->profiles().size())) return std::nullopt;
            return env_.eq->profiles()[static_cast<std::size_t>(i)].id;
        };
        connect(row, &Pressable::clicked, this, [this, idAt] {
            if (auto id = idAt()) pick(*id);
        });
        connect(row, &ContextPressable::contextRequested, this, [this, idAt](QPointF at) {
            if (auto id = idAt()) openMenu(*id, at);
        });
        profileRows_.push_back(row);
    }
    for (std::size_t i = 0; i < profiles.size(); ++i) {
        ProfileRow* row = profileRows_[i];
        row->setLabel(qs(profiles[i].name));
        row->setSelected(active == profiles[i].id);
        row->setEditing(edited && edited->id == profiles[i].id);
    }
    polish();
}

void EqPage::renderEditor() {
    const EqProfile* p = editing();
    empty_->setVisible(!p);
    editor_->setVisible(p != nullptr);
    if (!p) {
        polish();
        return;
    }
    if (p->id != earFor_) {
        earFor_ = p->id;
        ear_ = Ear::Left;
    }
    const EqChannel& ch = *channel();
    name_->setText(qs(p->name));
    ears_->setVisible(p->perEar());
    join_->setVisible(p->perEar());
    split_->setVisible(!p->perEar());
    ears_->setSelected(ear_ == Ear::Left ? 0 : 1);

    std::optional<EqChannel> other;
    if (p->right) other = ear_ == Ear::Right ? p->left : *p->right;
    graph_->setChannels(ch, other, rate_);

    const bool autoPreamp = env_.eq && env_.eq->autoPreamp();
    autoSwitch_->setChecked(autoPreamp);
    autoValue_->setVisible(autoPreamp);
    preampBox_->setVisible(!autoPreamp);
    if (autoPreamp) autoValue_->setText(eq_math::oneDecimal(biquad::autoPreampDb(ch, rate_)) + QStringLiteral(" dB"));
    else preampBox_->setValue(ch.preampDb);

    syncFilterRows(ch);
    const int count = static_cast<int>(ch.filters.size());
    add_->setVisible(count < EqProfile::MAX_FILTERS);
    add_->setText(QStringLiteral("Add filter · %1/%2").arg(count).arg(EqProfile::MAX_FILTERS));
    polish();
}

void EqPage::syncFilterRows(const EqChannel& channel) {
    while (filterRows_.size() > channel.filters.size()) {
        delete filterRows_.back();
        filterRows_.pop_back();
    }
    while (filterRows_.size() < channel.filters.size()) {
        auto* row = new FilterRow(env_.ui, filters_->content());
        auto indexOf = [this, row] {
            return static_cast<int>(std::ranges::find(filterRows_, row) - filterRows_.begin());
        };
        connect(row, &FilterRow::changed, this, [this, indexOf](const EqFilter& f) { setFilter(indexOf(), f); });
        connect(row, &FilterRow::removeClicked, this, [this, indexOf] { removeFilter(indexOf()); });
        filterRows_.push_back(row);
    }
    for (std::size_t i = 0; i < filterRows_.size(); ++i) filterRows_[i]->setFilter(static_cast<int>(i), channel.filters[i]);
}

// --- Layout ---

void EqPage::geometryChange(const QRectF& next, const QRectF& previous) {
    Page::geometryChange(next, previous);
    if (next.size() != previous.size()) polish();
}

void EqPage::updatePolish() {
    const double w = width();
    const double g = metrics::GUTTER;

    // The title row: "On" and the switch sit right, on the title's bottom line (PageTitle's actions).
    state_->setPosition(QPointF(0, 0));
    const double toggleH = std::max(state_->implicitHeight(), enable_->height());
    state_->setY((toggleH - state_->implicitHeight()) / 2);
    enable_->setPosition(QPointF(state_->implicitWidth() + TOGGLE_GAP, (toggleH - enable_->height()) / 2));
    const double toggleW = enable_->x() + enable_->width();
    toggle_->setSize(QSizeF(toggleW, toggleH));
    header_->setPosition(QPointF(g, chromeTop()));
    header_->setWidth(std::max(0.0, w - 2 * g - toggleW - 2 * TOGGLE_GAP));
    const double headerH = header_->implicitHeight();
    // PageHeader keeps 18 px under its text row.
    toggle_->setPosition(QPointF(w - g - toggleW, chromeTop() + headerH - 18 - toggleH));

    const double top = chromeTop() + headerH;
    const double bottom = height() - BOTTOM - chromeBottom();

    // Left column.
    section_->setPosition(QPointF(g, top));
    noneRow_->setPosition(QPointF(g, top + section_->implicitHeight() + SECTION_GAP));
    noneRow_->setWidth(LEFT_W);
    const double buttonsH = std::max(paste_->implicitHeight(), openFile_->implicitHeight());
    const double buttonsY = bottom - buttonsH;
    paste_->setPosition(QPointF(g, buttonsY));
    openFile_->setPosition(QPointF(g + paste_->implicitWidth() + BUTTON_GAP, buttonsY));
    const double listY = noneRow_->y() + noneRow_->implicitHeight();
    list_->setPosition(QPointF(g, listY));
    list_->setSize(QSizeF(LEFT_W, std::max(0.0, buttonsY - BUTTONS_TOP - listY)));
    double y = 0;
    for (ProfileRow* row : profileRows_) {
        row->setPosition(QPointF(0, y));
        row->setWidth(LEFT_W);
        y += row->implicitHeight();
    }
    list_->setContentHeight(y);

    // Right column.
    const double x = g + LEFT_W + COLUMN_GAP;
    const double rightW = std::max(0.0, w - g - x);
    empty_->setPosition(QPointF(x, top));
    empty_->setWidth(rightW);
    editor_->setPosition(QPointF(x, top));
    editor_->setSize(QSizeF(rightW, std::max(0.0, bottom - top)));
    layoutEditor(0, 0, rightW, editor_->height());
}

void EqPage::layoutEditor(double x0, double top, double width, double bottom) {
    // Title row: the name takes what the ear controls leave.
    double right = x0 + width;
    double rowH = name_->implicitHeight();
    for (QQuickItem* item : {static_cast<QQuickItem*>(join_), static_cast<QQuickItem*>(ears_), static_cast<QQuickItem*>(split_)}) {
        if (item->isVisible()) rowH = std::max(rowH, item->implicitHeight());
    }
    for (QQuickItem* item : {static_cast<QQuickItem*>(join_), static_cast<QQuickItem*>(split_), static_cast<QQuickItem*>(ears_)}) {
        if (!item->isVisible()) continue;
        right -= item->implicitWidth();
        item->setPosition(QPointF(right, top + std::round((rowH - item->implicitHeight()) / 2)));
        right -= TITLE_ROW_GAP;
    }
    name_->setPosition(QPointF(x0, top + std::round((rowH - name_->implicitHeight()) / 2)));
    name_->setWidth(std::max(0.0, right - x0));
    double y = top + rowH + EDITOR_GAP;

    graph_->setPosition(QPointF(x0, y));
    graph_->setSize(QSizeF(width, EqGraph::HEIGHT));
    y += EqGraph::HEIGHT + EDITOR_GAP;

    // Preamp row.
    QQuickItem* value = preampBox_->isVisible() ? static_cast<QQuickItem*>(preampBox_) : autoValue_;
    if (value == preampBox_) preampBox_->setWidth(PREAMP_BOX_W);
    const double valueW = value == preampBox_ ? PREAMP_BOX_W : autoValue_->implicitWidth();
    const double valueH = value == preampBox_ ? preampBox_->implicitHeight() : autoValue_->implicitHeight();
    rowH = std::max({preampLabel_->implicitHeight(), valueH, autoSwitch_->height(), autoNote_->implicitHeight()});
    auto centre = [&](QQuickItem* item, double px, double h) { item->setPosition(QPointF(px, y + std::round((rowH - h) / 2))); };
    double px = x0;
    centre(preampLabel_, px, preampLabel_->implicitHeight());
    px += PREAMP_LABEL_W + PREAMP_GAP;
    centre(value, px, valueH);
    px += valueW + PREAMP_GAP + AUTO_SPACER + PREAMP_GAP;
    centre(autoSwitch_, px, autoSwitch_->height());
    px += autoSwitch_->width() + PREAMP_GAP;
    centre(autoNote_, px, autoNote_->implicitHeight());
    y += rowH + EDITOR_GAP;

    // Column headings over the filter rows.
    const double widths[] = {FilterRow::SWITCH_W, FilterRow::TYPE_W, FilterRow::FREQ_W, FilterRow::GAIN_W, FilterRow::Q_W};
    px = x0 + COLUMNS_INDENT;
    double headH = 0;
    for (std::size_t i = 0; i < columns_.size(); ++i) {
        columns_[i]->setPosition(QPointF(px, y));
        columns_[i]->setWidth(widths[i]);
        px += widths[i] + FilterRow::GAP;
        headH = std::max(headH, columns_[i]->implicitHeight());
    }
    y += headH + EDITOR_GAP;

    // The filters scroll in what is left.
    filters_->setPosition(QPointF(x0, y));
    filters_->setSize(QSizeF(width, std::max(0.0, bottom - y)));
    double rowsY = 0;
    for (FilterRow* row : filterRows_) {
        row->setPosition(QPointF(0, rowsY));
        row->setWidth(width);
        rowsY += row->height();
    }
    double contentH = rowsY;
    if (add_->isVisible()) {
        add_->setPosition(QPointF(0, rowsY + ADD_TOP));
        contentH = rowsY + ADD_TOP + add_->implicitHeight();
    }
    filters_->setContentHeight(contentH);
}

}  // namespace apollo::ui
