// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/config/atomic_file.hpp"

#include <fstream>
#include <iterator>
#include <stdexcept>

namespace apollo::services {

void writeFileAtomically(const std::filesystem::path& file, std::string_view text) {
    if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path());
    auto tmp = file;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.close();
        if (!out) throw std::runtime_error("Can't write " + tmp.string());
    }
    std::filesystem::rename(tmp, file);
}

std::optional<std::string> readTextFile(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (in.bad()) return std::nullopt;
    return text;
}

}  // namespace apollo::services
