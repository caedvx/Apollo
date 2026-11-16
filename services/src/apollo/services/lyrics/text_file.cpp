// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/lyrics/text_file.hpp"

#include <fstream>
#include <iterator>
#include <system_error>

#include "apollo/error.hpp"

namespace apollo::services {

std::optional<std::string> readTextFile(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (in.bad()) return std::nullopt;
    return text;
}

void writeTextFileAtomically(const std::filesystem::path& file, std::string_view text) {
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (error) throw ApiError{"Cannot create " + file.parent_path().string() + ": " + error.message()};

    std::filesystem::path tmp = file;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.close();
        if (!out) {
            std::filesystem::remove(tmp, error);
            throw ApiError{"Cannot write " + tmp.string()};
        }
    }
    std::filesystem::rename(tmp, file, error);
    if (error) {
        std::error_code ignored;
        std::filesystem::remove(tmp, ignored);
        throw ApiError{"Cannot replace " + file.string() + ": " + error.message()};
    }
}

}  // namespace apollo::services
