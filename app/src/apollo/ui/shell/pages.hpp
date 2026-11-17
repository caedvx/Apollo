// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QQuickItem>
#include <QString>
#include <functional>

#include "apollo/ui/shell/dest.hpp"

namespace apollo::ui {

class Text;

/// Base for a destination's page. The shell sizes it to the pages area and says how much of its top and bottom the
/// floating chrome covers, so scrolling content can start below the top bar and end above the player bar.
class Page : public QQuickItem {
    Q_OBJECT

public:
    using QQuickItem::QQuickItem;

    /// Room at the top in the page's own coordinates (the top bar and the page's glass header, when the page runs
    /// under them; 0 for pages the shell already starts below the chrome).
    double chromeTop() const { return chromeTop_; }
    double chromeBottom() const { return chromeBottom_; }
    void setChrome(double top, double bottom);

    /// A key the shell didn't use (AppShell PageKeys); true when the page handled it.
    virtual bool pageKey(int key);
    /// The page was chosen again while already on screen (its rail item, or "/" and Ctrl+F for Search): put the
    /// keyboard where the page's main input is. Nothing by default.
    virtual void focusPrimary() {}

signals:
    void chromeChanged();

private:
    double chromeTop_ = 0;
    double chromeBottom_ = 0;
};

/// Makes the page for a destination, parented to `parent`. Later plans supply the real pages.
using PageFactory = std::function<Page*(const Dest& dest, QQuickItem* parent)>;

QString destTitle(Dest::Kind kind);

/// Pages the shell starts below the chrome; every other page runs up under the top bar and its glass header.
bool startsBelowChrome(Dest::Kind kind);

/// Stand-in page until the real one exists: its title in the display face at the page gutter.
class PlaceholderPage : public Page {
    Q_OBJECT

public:
    PlaceholderPage(const QString& title, QQuickItem* parent = nullptr);
    void setTitle(const QString& title);

private:
    void place();

    Text* title_;
};

PageFactory placeholderPages();

}  // namespace apollo::ui
