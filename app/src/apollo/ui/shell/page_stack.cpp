// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/shell/page_stack.hpp"

#include <algorithm>

namespace apollo::ui {

int railIndex(Dest::Kind kind) {
    const auto& items = railItems();
    auto it = std::ranges::find(items, kind, &RailItem::kind);
    if (it != items.end()) return static_cast<int>(it - items.begin());
    return kind == Dest::Kind::Settings ? static_cast<int>(items.size()) : -1;
}

void PageStack::open(const Dest& dest) {
    if (current() == dest) return;
    move_ = NavMove::Forward;
    stack_.push_back(dest);
}

void PageStack::reset(const Dest& dest) {
    move_ = railIndex(dest.kind) >= railIndex(root().kind) ? NavMove::Down : NavMove::Up;
    stack_.assign(1, dest);
}

bool PageStack::back() {
    if (stack_.size() <= 1) return false;
    move_ = NavMove::Back;
    stack_.pop_back();
    return true;
}

int PageStack::indexOf(const Dest& dest) const {
    auto it = std::ranges::find(stack_, dest);
    return it == stack_.end() ? -1 : static_cast<int>(it - stack_.begin());
}

}  // namespace apollo::ui
