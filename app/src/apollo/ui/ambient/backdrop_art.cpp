// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/ui/ambient/backdrop_art.hpp"

namespace apollo::ui {

void BackdropArt::claim(const void* by, const QString& coverArt) {
    owner_ = by;
    if (override_ == coverArt) return;
    override_ = coverArt;
    emit changed();
}

void BackdropArt::release(const void* by) {
    if (!by || owner_ != by) return;
    owner_ = nullptr;
    if (override_.isEmpty()) return;
    override_.clear();
    emit changed();
}

}  // namespace apollo::ui
