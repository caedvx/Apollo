// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointer>
#include <QString>
#include <QTimer>
#include <memory>
#include <optional>
#include <string>

#include "apollo/model/models.hpp"
#include "apollo/ui/shell/pages.hpp"

namespace apollo::ui {

struct PageEnv;
class ScrollView;
class SearchBar;
class Text;

/// Search the library (port of BrowsePages SearchScreen). The query field sits on the shell's glass header and
/// has the keyboard as soon as the page appears; typing waits until the keys pause (220 ms), then asks search3 and
/// shows them in the CD world: artists as discs on glass cards and albums as jewel cases, each in a line that
/// scrolls sideways, then the songs as a grid of glass tiles. An artist opens its page, an album its page, a song
/// plays the found songs from there. Escape or an empty field clears the results.
class SearchPage : public Page {
    Q_OBJECT

public:
    /// How long typing must pause before a search (BrowsePages delay(220)).
    static constexpr int DEBOUNCE_MS = 220;

    SearchPage(PageEnv& env, QQuickItem* parent = nullptr);
    ~SearchPage() override;

    bool pageKey(int key) override;
    /// Back into the search field, as when the page opens.
    void focusPrimary() override;

    /// What the field holds; changing it behaves like typing it.
    QString query() const { return query_; }
    void setQuery(const QString& query);
    /// The results on screen, if any (tests).
    const std::optional<SearchResult>& result() const { return result_; }
    /// The line shown instead of results ("Type to search your library." ...), empty while results show.
    QString message() const;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;

private:
    void edited(const QString& text);
    void search();
    void show();
    void buildResults();
    void layoutResults();
    void place();
    void markPlaying();

    PageEnv& env_;
    QPointer<SearchBar> bar_;
    ScrollView* results_;
    /// This result's titles and cards, under one item that the next result replaces whole.
    struct Cards;
    std::unique_ptr<Cards> cards_;
    Text* message_;
    QTimer debounce_;
    QString query_;
    std::optional<SearchResult> result_;
    QString error_;
    /// Bumped by every search and every clear, so an answer to an older query is dropped.
    int serial_ = 0;
};

}  // namespace apollo::ui
