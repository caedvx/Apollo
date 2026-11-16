// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <stdexcept>

namespace apollo {

struct ApiError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

}  // namespace apollo
