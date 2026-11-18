// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/pages/songs_page.hpp"

#include <algorithm>
#include <random>

#include "apollo/services/api/player_actions.hpp"
#include "apollo/ui/controls/controls.hpp"
#include "apollo/ui/library/library_data.hpp"
#include "apollo/ui/pages/songs_genres.hpp"
#include "apollo/ui/pages/songs_runs.hpp"
#include "apollo/ui/scene/text.hpp"
#include "apollo/ui/shell/app_shell.hpp"
#include "apollo/ui/shell/page_env.hpp"
#include "apollo/ui/theme/theme.hpp"

namespace apollo::ui {

namespace {

// SongsPage numbers.
constexpr double CARD_MAX = 1100;  // widest an album's card gets
constexpr double SIDE = 16;
constexpr double RUN_GAP = 16;  // between two albums' cards
constexpr double TOP_GAP = 4;
constexpr double BOTTOM_GAP = 40;
constexpr double HIDE_AFTER = 40;  // scrolled this far, the header goes
constexpr double HEADER_PAD_X = 14;
constexpr double HEADER_PAD_Y = 16;
constexpr double TITLE_SIZE = 30;
constexpr double SUBTITLE_TOP = 2;
constexpr double SORT_END = 12;
constexpr double BUTTON_GAP = 10;
constexpr double CHIPS_TOP = 14;

QFont titleFont() {
    QFont font = type::display();
    font.setPointSizeF(TITLE_SIZE * 0.75);  // px to pt, as theme.cpp
    font.setLetterSpacing(QFont::AbsoluteSpacing, -0.025 * TITLE_SIZE);
    return font;
}

}  // namespace

/// The page's title row: "Songs" over the count, the sort choice, Retry (after a failure) and Shuffle all; under it
/// the genre chips, once there are genres.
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

        double height = HEADER_PAD_Y * 2 + rowH;
        if (genres) {
            genres->setPosition(QPointF(HEADER_PAD_X, HEADER_PAD_Y + rowH + CHIPS_TOP));
            genres->setSize(QSizeF(std::max(0.0, width() - 2 * HEADER_PAD_X), genres->implicitHeight()));
            height += CHIPS_TOP + genres->implicitHeight();
        }
        setImplicitHeight(height);
    }

    Text* title;
    Text* subtitle;
    Segmented* sort;
    PillButton* retry;
    PillButton* shuffle;
    GenreChips* genres = nullptr;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override {
        QQuickItem::geometryChange(next, previous);
        if (next.width() != previous.width()) layout();
    }
};

SongsPage::SongsPage(PageEnv& env, QQuickItem* parent) : Page(parent), env_(env), list_(new RunList(this)) {
    list_->setGap(RUN_GAP);
    list_->setDelegate(
        [this](QQuickItem* parent) {
            auto* card = new AlbumRunCard(env_, parent);
            // The case plays the album alone (SongsPage AlbumRun); a track the whole list from there (RunTrack).
            connect(card, &AlbumRunCard::playRun, this, [this, card] {
                const auto first = arranged_.ordered.begin() + card->run().start;
                env_.player.playQueue(std::vector<Song>(first, first + card->run().size), 0);
            });
            connect(card, &AlbumRunCard::playFrom, this,
                    [this](int index) { env_.player.playQueue(arranged_.ordered, index); });
            return card;
        },
        [this](QQuickItem* item, int index) {
            const SongsRun run = arranged_.runs[static_cast<size_t>(index)];
            static_cast<AlbumRunCard*>(item)->setRun(arranged_.ordered, run, playingId_);
        });

    connect(list_, &ScrollView::scrolled, this, [this](double offset) { showHeader(offset <= HIDE_AFTER); });
    connect(this, &Page::chromeChanged, this, &SongsPage::place);
    connect(&env_.library, &LibraryData::songsProgress, this, [this](int loaded, const QString& genre) {
        if (done_ || genre != genre_) return;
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
    env_.library.genres(this, [this](const std::vector<Genre>& genres) {
        genres_ = genres;
        updateHeader();
    });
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

void SongsPage::setGenre(const QString& genre) {
    if (genre == genre_) return;
    genre_ = genre;
    // The other genre's songs go at once; the count starts again from nothing.
    songs_.clear();
    loaded_ = 0;
    arrange();
    list_->scrollTo(0);
    load();
}

void SongsPage::load() {
    failed_ = false;
    done_ = false;
    updateHeader();
    // A cached list answers before genreSongs() returns, which is fine: the flags are already reset. An answer for a
    // genre that is no longer chosen is dropped.
    env_.library.genreSongs(
        genre_, this,
        [this, genre = genre_](const std::vector<Song>& songs) {
            if (genre != genre_) return;
            songs_ = songs;
            loaded_ = static_cast<int>(songs.size());
            done_ = true;
            arrange();
            updateHeader();
        },
        [this, genre = genre_](const QString&) {
            if (genre != genre_) return;
            failed_ = true;
            updateHeader();
        });
}

void SongsPage::arrange() {
    arranged_ = arrangeSongs(songs_, sort_);
    std::vector<double> heights;
    heights.reserve(arranged_.runs.size());
    for (const SongsRun& run : arranged_.runs) {
        heights.push_back(AlbumRunCard::heightFor(arranged_.ordered[static_cast<size_t>(run.start)], run.size));
    }
    list_->setHeights(std::move(heights));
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
    if (!header_->genres && !genres_.empty()) {
        header_->genres = new GenreChips(genres_, genre_, header_);
        connect(header_->genres, &GenreChips::picked, this, &SongsPage::setGenre);
    }
    if (header_->genres) header_->genres->setSelected(genre_);
    header_->layout();
    // A header hosted in the page (no shell) takes the room it now needs.
    if (!env_.shell) place();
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
