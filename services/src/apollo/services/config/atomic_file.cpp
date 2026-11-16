// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/config/atomic_file.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <fstream>
#include <iterator>
#include <system_error>

#include "apollo/error.hpp"

namespace apollo::services {

namespace {

/// Writes all of `text` to a new `file` and syncs it to disk; false (with errno set) when any step fails.
bool writeAndSync(const std::filesystem::path& file, std::string_view text) {
    const int fd = ::open(file.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return false;
    bool ok = true;
    std::size_t done = 0;
    while (ok && done < text.size()) {
        const auto written = ::write(fd, text.data() + done, text.size() - done);
        if (written < 0 && errno == EINTR) continue;
        if (written < 0) ok = false;
        else done += static_cast<std::size_t>(written);
    }
    // Without fsync a crash after the rename can leave the new name pointing at an empty file.
    if (ok && ::fsync(fd) != 0) ok = false;
    const int firstError = errno;
    const bool closed = ::close(fd) == 0;
    if (!ok) errno = firstError;  // report the write or sync failure, not close's
    return ok && closed;
}

}  // namespace

std::optional<std::string> readTextFile(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (in.bad()) return std::nullopt;
    return text;
}

void writeFileAtomically(const std::filesystem::path& file, std::string_view text) {
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (error) throw ApiError{"Cannot create " + file.parent_path().string() + ": " + error.message()};

    std::filesystem::path tmp = file;
    tmp += ".tmp";
    if (!writeAndSync(tmp, text)) {
        const std::string reason = std::strerror(errno);
        std::filesystem::remove(tmp, error);
        throw ApiError{"Cannot write " + tmp.string() + ": " + reason};
    }
    std::filesystem::rename(tmp, file, error);
    if (error) {
        std::error_code ignored;
        std::filesystem::remove(tmp, ignored);
        throw ApiError{"Cannot replace " + file.string() + ": " + error.message()};
    }
}

}  // namespace apollo::services
