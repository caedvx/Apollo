// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <vector>

#include "apollo/ui/shell/dest.hpp"

namespace apollo::ui {

/// Which way the last navigation went, which picks the page transition: rail switches drift up or down with the
/// selection, opening a page goes forward, back reverses.
enum class NavMove { Forward, Back, Up, Down };

/// The rail destinations followed by Settings: the order rail switches compare to pick Up or Down.
int railIndex(Dest::Kind kind);

/// The navigation history: a rail destination at the bottom, pages opened from it on top. Never empty.
class PageStack {
public:
    const std::vector<Dest>& entries() const { return stack_; }
    const Dest& current() const { return stack_.back(); }
    /// The rail destination everything above it was opened from.
    const Dest& root() const { return stack_.front(); }
    std::size_t size() const { return stack_.size(); }
    NavMove lastMove() const { return move_; }

    /// Pushes `dest` unless it is already showing.
    void open(const Dest& dest);
    /// Starts over at a rail destination; the move is Down when it sits at or after the current root on the rail.
    void reset(const Dest& dest);
    /// Pops one page; false (and nothing changes) at the root.
    bool back();
    /// Where `dest` first appears, or -1.
    int indexOf(const Dest& dest) const;

private:
    std::vector<Dest> stack_{Dest{}};
    NavMove move_ = NavMove::Forward;
};

}  // namespace apollo::ui
