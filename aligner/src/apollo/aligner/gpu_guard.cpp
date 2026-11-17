// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/aligner/gpu_guard.hpp"

#include <unistd.h>

#include <charconv>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <optional>
#include <sstream>
#include <ranges>
#include <string>
#include <system_error>
#include <vector>

#include "apollo/services/output/run_command.hpp"
#include "apollo/text.hpp"

namespace apollo::aligner {

namespace {

// The whole field must be a number, like the old app's toLongOrNull.
std::optional<std::int64_t> toLong(std::string_view text) {
    if (!text.empty() && text.front() == '+') text.remove_prefix(1);
    std::int64_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() || text.empty()) return std::nullopt;
    return value;
}

// Field 4 of /proc/<pid>/stat is the parent pid; field 2 is the command name in parentheses, which may itself
// contain spaces, so parsing starts after the last ')'.
std::optional<std::int64_t> parentOf(const std::filesystem::path& statFile) {
    std::ifstream in(statFile);
    std::string stat;
    if (!std::getline(in, stat)) return std::nullopt;
    const auto close = stat.rfind(')');
    if (close == std::string::npos) return std::nullopt;
    std::istringstream rest(stat.substr(close + 1));
    std::string state;
    std::int64_t parent = 0;
    if (!(rest >> state >> parent)) return std::nullopt;
    return parent;
}

}  // namespace

bool othersUsingGpu(std::string_view csv, const std::set<std::int64_t>& own, std::int64_t minMiB) {
    for (const auto part : std::views::split(csv, '\n')) {
        const std::string_view line(part.begin(), part.end());
        const auto comma = line.find(',');
        const auto pid = toLong(ascii::trim(line.substr(0, comma)));
        if (!pid) continue;
        std::optional<std::int64_t> mib;
        if (comma != std::string_view::npos) {
            const std::string_view rest = line.substr(comma + 1);
            mib = toLong(ascii::trim(rest.substr(0, rest.find(','))));
        }
        if (!own.contains(*pid) && mib.value_or(std::numeric_limits<std::int64_t>::max()) >= minMiB) return true;
    }
    return false;
}

std::set<std::int64_t> ownProcessTree() {
    std::multimap<std::int64_t, std::int64_t> children;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator("/proc", error)) {
        const auto pid = toLong(entry.path().filename().string());
        if (!pid) continue;
        if (const auto parent = parentOf(entry.path() / "stat")) children.emplace(*parent, *pid);
    }
    std::set<std::int64_t> tree{::getpid()};
    std::vector<std::int64_t> todo{::getpid()};
    while (!todo.empty()) {
        const std::int64_t pid = todo.back();
        todo.pop_back();
        const auto [first, last] = children.equal_range(pid);
        for (auto it = first; it != last; ++it) {
            if (tree.insert(it->second).second) todo.push_back(it->second);
        }
    }
    return tree;
}

bool NvidiaGpuGuard::othersBusy() {
    const auto csv = services::runCommand(
        {"nvidia-smi", "--query-compute-apps=pid,used_memory", "--format=csv,noheader,nounits"});
    if (!csv) return false;
    return othersUsingGpu(*csv, ownProcessTree(), minMiB_);
}

}  // namespace apollo::aligner
