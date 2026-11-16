// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>

/// ASCII-only text helpers, independent of the C locale (Qt changes it with setlocale).
namespace apollo::ascii {

bool isSpace(char c);
std::string_view trim(std::string_view s);
std::string lowerAscii(std::string s);
std::string upperAscii(std::string s);

}  // namespace apollo::ascii
