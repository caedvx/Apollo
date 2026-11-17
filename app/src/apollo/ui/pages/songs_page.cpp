// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/songs_page.hpp"

#include <algorithm>
#include <random>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/controls/hover_background.hpp"
#include "apollo/ui/library/context_menu.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/library/widgets.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/scene/virtual_list.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// SongsPage numbers.
constexpr double CARD_MAX = 1100;  // widest the list gets
constexpr double SIDE = 16;
constexpr double TOP_GAP = 4;
constexpr double BOTTOM_GAP = 40;
constexpr double HIDE_AFTER = 40;  // scrolled this far, the header goes
constexpr double HEADER_PAD_X = 14;
constexpr double HEADER_PAD_Y = 16;
constexpr double TITLE_SIZE = 30;
constexpr double SUBTITLE_TOP = 2;
constexpr double SORT_END = 12;
constexpr double BUTTON_GAP = 10;
// The album heading row (a flat stand-in for the old app's glass card per album).
constexpr double HEADING_PAD_X = 12;
constexpr double HEADING_THUMB = 40;
constexpr double HEADING_THUMB_RADIUS = 6;
constexpr double HEADING_TEXT_GAP = 12;
constexpr double HEADING_RADIUS = 12;

QString qs(const std::string& text) { return QString::fromStdString(text); }

QFont titleFont() {
    QFont font = type::display();
    font.setPointSizeF(TITLE_SIZE * 0.75);  // px to pt, as theme.cpp
    font.setLetterSpacing(QFont::AbsoluteSpacing, -0.025 * TITLE_SIZE);
    return font;
}

/// The album a run of songs comes from, as far as its first song tells.
Album albumOf(const Song& first, int songCount) {
    return Album{.id = first.albumId.value_or(first.id), .name = first.album.value_or(first.title), .artist = first.artist,
                 .artistId = first.artistId, .coverArt = first.coverArt, .year = first.year, .songCount = songCount};
}

/// An album's heading above its songs: cover thumb, album title, "artist · year". Click plays the album.
class RunHeading : public ContextPressable {
public:
    RunHeading(UiContext& ui, QQuickItem* parent) : ContextPressable(parent) {
        new HoverBackground(this, HEADING_RADIUS);
        cover_ = new CoverImage(ui.covers, this);
        cover_->setRadius(HEADING_THUMB_RADIUS);
        cover_->setSize(QSizeF(HEADING_THUMB, HEADING_THUMB));
        title_ = new Text(QString(), type::section(), colors::OnBg, this);
        detail_ = new Text(QString(), type::detail(), colors::OnBgMuted, this);
    }

    void setRun(const Song& first) {
        cover_->setCover(first.coverArt ? qs(*first.coverArt) : QString());
        title_->setText(qs(first.album.value_or(std::string())));
        QStringList parts;
        if (first.artist && !first.artist->empty()) parts << qs(*first.artist);
        if (first.year) parts << QString::number(*first.year);
        detail_->setText(parts.join(QStringLiteral(" · ")));
        layout();
    }

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        ContextPressable::geometryChange(next, previous);
        if (next.size() != previous.size()) layout();
    }

private:
    void layout() {
        const double mid = height() / 2;
        cover_->setPosition(QPointF(HEADING_PAD_X, mid - HEADING_THUMB / 2));
        const double x = HEADING_PAD_X + HEADING_THUMB + HEADING_TEXT_GAP;
        const double textW = std::max(0.0, width() - x - HEADING_PAD_X);
        const double textH = title_->implicitHeight() + detail_->implicitHeight();
        title_->setPosition(QPointF(x, mid - textH / 2));
        title_->setWidth(std::min(textW, title_->implicitWidth()));
        detail_->setPosition(QPointF(x, mid - textH / 2 + title_->implicitHeight()));
        detail_->setWidth(std::min(textW, detail_->implicitWidth()));
    }

    CoverImage* cover_;
    Text* title_;
    Text* detail_;
};

/// One row of the virtual list: either an album heading or a song, whichever its line is.
class LineItem : public QQuickItem {
public:
    LineItem(UiContext& ui, QQuickItem* parent)
        : QQuickItem(parent), heading(new RunHeading(ui, this)), row(new SongRow(ui, this)) {}

    RunHeading* heading;
    SongRow* row;
    /// Which SongsArrangement::lines entry this item shows right now (it changes as the list recycles it).
    int line = -1;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        QQuickItem::geometryChange(next, previous);
        heading->setSize(next.size());
        row->setSize(next.size());
    }
};

}  // namespace

/// The page's title row: "Songs" over the count, the sort choice, Retry (after a failure) and Shuffle all.
class SongsHeader : public QQuickItem {
public:
    SongsHeader(UiContext& ui, QQuickItem* parent = nullptr) : QQuickItem(parent) {
        title = new Text(QStringLiteral("Songs"), titleFont(), colors::OnBg, this);
        subtitle = new Text(QString(), type::detail(), colors::OnBgMuted, this);
        sort = new Segmented(ui, songSortLabels(), this);
        retry = new PillButton(ui, QStringLiteral("Retry"), false, {}, this);
        shuffle = new PillButton(ui, QStringLiteral("Shuffle all"), true, QStringLiteral("shuffle"), this);
        layout();
    }

    void layout() {
        const double titleH = title->implicitHeight() + SUBTITLE_TOP + subtitle->implicitHeight();
        double rowH = std::max(titleH, sort->implicitHeight());
        for (PillButton* b : {retry, shuffle}) rowH = std::max(rowH, b->implicitHeight());
        const double mid = HEADER_PAD_Y + rowH / 2;

        // From the right edge leftwards: the buttons, then the sort choice; the title gets what is left.
        double x = width() - HEADER_PAD_X;
        bool anyButton = false;
        for (PillButton* b : {shuffle, retry}) {
            if (!b->isVisible()) continue;
            if (anyButton) x -= BUTTON_GAP;
            x -= b->implicitWidth();
            b->setSize(QSizeF(b->implicitWidth(), b->implicitHeight()));
            b->setPosition(QPointF(x, mid - b->implicitHeight() / 2));
            anyButton = true;
        }
        x -= sort->implicitWidth() + (anyButton ? SORT_END : 0);
        sort->setSize(QSizeF(sort->implicitWidth(), sort->implicitHeight()));
        sort->setPosition(QPointF(x, mid - sort->implicitHeight() / 2));

        const double textW = std::max(0.0, x - HEADER_PAD_X - SORT_END);
        title->setPosition(QPointF(HEADER_PAD_X, mid - titleH / 2));
        title->setWidth(std::min(textW, title->implicitWidth()));
        subtitle->setPosition(QPointF(HEADER_PAD_X, mid - titleH / 2 + title->implicitHeight() + SUBTITLE_TOP));
        subtitle->setWidth(std::min(textW, subtitle->implicitWidth()));
        setImplicitHeight(HEADER_PAD_Y * 2 + rowH);
    }

    Text* title;
    Text* subtitle;
    Segmented* sort;
    PillButton* retry;
    PillButton* shuffle;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        QQuickItem::geometryChange(next, previous);
        if (next.width() != previous.width()) layout();
    }
};

SongsPage::SongsPage(PageEnv& env, QQuickItem* parent) : Page(parent), env_(env), list_(new VirtualList(this)) {
    list_->setRowHeight(SongRow::heightFor(false));
    list_->setDelegate(
        [this](QQuickItem* parent) {
            auto* item = new LineItem(env_.ui, parent);
            connect(item->row, &Pressable::clicked, this, [this, item] { playLine(item->line); });
            connect(item->heading, &Pressable::clicked, this, [this, item] { playLine(item->line); });
            connect(item->row, &ContextPressable::contextRequested, this, [this, item](QPointF at) {
                ContextMenu::open(env_.ui, item, at, menus::forSong(env_, item->row->song()));
            });
            connect(item->heading, &ContextPressable::contextRequested, this, [this, item](QPointF at) {
                const SongsLine& line = arranged_.lines[static_cast<size_t>(item->line)];
                const Song& first = arranged_.ordered[static_cast<size_t>(line.runStart)];
                ContextMenu::open(env_.ui, item, at, menus::forAlbum(env_, albumOf(first, line.runSize)));
            });
            connect(item->row, &SongRow::starToggled, this, [this, item](bool starred) {
                env_.library.setStarred(StarTargets{.songIds = {item->row->song().id}}, starred);
            });
            return item;
        },
        [this](QQuickItem* view, int index) {
            auto* item = static_cast<LineItem*>(view);
            item->line = index;
            const SongsLine& line = arranged_.lines[static_cast<size_t>(index)];
            const Song& song = arranged_.ordered[static_cast<size_t>(line.song)];
            item->heading->setVisible(line.heading);
            item->row->setVisible(!line.heading);
            if (line.heading) {
                item->heading->setObjectName(QStringLiteral("run:") + qs(song.albumId.value_or(song.id)));
                item->heading->setRun(song);
                return;
            }
            item->row->setObjectName(QStringLiteral("song:") + qs(song.id));
            // The track number, or the place in the run for a song without one.
            item->row->setSong(song, song.track.value_or(line.song - line.runStart + 1));
            item->row->setPlaying(song.id == playingId_);
            item->row->setStarred(env_.library.isStarred(song.id, song.starred));
        });

    connect(list_, &ScrollView::scrolled, this, [this](double offset) { showHeader(offset <= HIDE_AFTER); });
    connect(this, &Page::chromeChanged, this, &SongsPage::place);
    connect(&env_.library, &LibraryData::songsProgress, this, [this](int loaded) {
        if (done_) return;
        loaded_ = loaded;
        updateHeader();
    });
    connect(&env_.library, &LibraryData::changed, this, &SongsPage::load);
    connect(&env_.player, &services::PlayerActions::stateChanged, this, &SongsPage::onPlayerChanged);

    // state() returns a copy: keep it alive while reading the song it points into.
    const services::PlayerState state = env_.player.state();
    if (const Song* current = state.current()) playingId_ = current->id;
    showHeader(true);
    load();
}

SongsPage::~SongsPage() = default;

bool SongsPage::pageKey(int key) { return list_->scrollKey(key); }

QString SongsPage::subtitle() const {
    const int count = done_ ? static_cast<int>(songs_.size()) : loaded_;
    QString text = QStringLiteral("%1 songs").arg(count);
    if (failed_) text += QStringLiteral(" · some couldn't load");
    else if (!done_) text += QStringLiteral("…");
    return text;
}

void SongsPage::setSort(SongSort sort) {
    if (sort == sort_) return;
    sort_ = sort;
    arrange();
    list_->scrollTo(0);
    updateHeader();
}

void SongsPage::load() {
    failed_ = false;
    done_ = false;
    updateHeader();
    // A cached library answers before songs() returns, which is fine: the flags are already reset.
    env_.library.songs(
        this,
        [this](const std::vector<Song>& songs) {
            songs_ = songs;
            loaded_ = static_cast<int>(songs.size());
            done_ = true;
            arrange();
            updateHeader();
        },
        [this](const QString&) {
            failed_ = true;
            updateHeader();
        });
}

void SongsPage::arrange() {
    arranged_ = arrangeSongs(songs_, sort_);
    list_->setCount(static_cast<int>(arranged_.lines.size()));
}

void SongsPage::geometryChange(const QRectF& next, const QRectF& previous) {
    Page::geometryChange(next, previous);
    if (next.size() != previous.size()) place();
}

void SongsPage::place() {
    // Without a shell (demos, tests) the header lives in the page, below the chrome.
    const bool hosted = header_ && !env_.shell;
    double top = chromeTop();
    if (hosted) {
        header_->setPosition(QPointF(0, chromeTop()));
        header_->setSize(QSizeF(width(), header_->implicitHeight()));
        if (header_->isVisible()) top += header_->implicitHeight();
    }
    room_ = std::max(room_, top);
    list_->setPosition(QPointF(0, 0));
    list_->setSize(size());
    list_->setPadding(room_ + TOP_GAP, BOTTOM_GAP + chromeBottom());
    list_->setGutter(std::max(SIDE, (width() - CARD_MAX) / 2));
}

SongsHeader* SongsPage::makeHeader() {
    auto* header = new SongsHeader(env_.ui);
    connect(header->sort, &Segmented::selected, this, [this](int index) { setSort(static_cast<SongSort>(index)); });
    connect(header->retry, &Pressable::clicked, this, &SongsPage::load);
    connect(header->shuffle, &Pressable::clicked, this, [this] {
        std::vector<Song> shuffled = arranged_.ordered;
        std::shuffle(shuffled.begin(), shuffled.end(), std::mt19937{std::random_device{}()});
        env_.player.playQueue(shuffled, 0);
    });
    return header;
}

void SongsPage::showHeader(bool show) {
    if (!env_.shell) {
        if (!header_) {
            header_ = makeHeader();
            header_->setParentItem(this);
            header_->setParent(this);
        }
        header_->setVisible(show);
        updateHeader();
        place();
        return;
    }
    // The shell draws the header on its glass and deletes it when released, so it is made afresh each time.
    if (show == (header_ != nullptr)) return;
    if (show) {
        header_ = makeHeader();
        updateHeader();
        env_.shell->claimHeader(this, header_);
    } else {
        env_.shell->releaseHeader(this);
        header_ = nullptr;
    }
}

void SongsPage::updateHeader() {
    if (!header_) return;
    header_->subtitle->setText(subtitle());
    header_->retry->setVisible(failed_);
    header_->shuffle->setVisible(!arranged_.ordered.empty());
    header_->sort->setSelected(static_cast<int>(sort_));
    header_->layout();
}

void SongsPage::playLine(int index) {
    if (index < 0 || index >= static_cast<int>(arranged_.lines.size())) return;
    const SongsLine& line = arranged_.lines[static_cast<size_t>(index)];
    if (line.heading) {
        // The album alone, from its first track (the old app's jewel case).
        const auto first = arranged_.ordered.begin() + line.runStart;
        env_.player.playQueue(std::vector<Song>(first, first + line.runSize), 0);
        return;
    }
    // A track plays the whole list from there (SongsPage RunTrack: playQueue(ordered, i)).
    env_.player.playQueue(arranged_.ordered, line.song);
}

void SongsPage::onPlayerChanged() {
    const services::PlayerState state = env_.player.state();
    const Song* current = state.current();
    const std::string id = current ? current->id : std::string();
    if (id == playingId_) return;
    playingId_ = id;
    list_->refresh();
}

}  // namespace apollo::ui
