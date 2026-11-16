// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/eq/eq_store.hpp"

#include <QString>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "apollo/eq/eq_json.hpp"

namespace apollo::services {

namespace fs = std::filesystem;

namespace {

std::optional<std::string> readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream buffer;
    buffer << in.rdbuf();
    if (in.bad()) return std::nullopt;
    return std::move(buffer).str();
}

// The id becomes a file name, so "../x" or "a/b" must never get that far.
bool safeId(const std::string& id) {
    if (id.empty()) return false;
    return std::ranges::all_of(id, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
    });
}

// the old app's lowercase() then String comparison: Unicode lowercasing, UTF-16 code unit order.
QString sortKey(const EqProfile& p) { return QString::fromStdString(p.name).toLower(); }

}  // namespace

EqStore::EqStore(fs::path dir) : dir_(std::move(dir)) {}

std::vector<EqProfile> EqStore::list() const {
    std::vector<EqProfile> out;
    std::error_code ec;
    if (!fs::is_directory(dir_, ec)) return out;
    // The range-for form would throw if reading the next entry failed; increment(ec) reports it instead.
    fs::directory_iterator it(dir_, ec);
    for (; !ec && it != fs::directory_iterator(); it.increment(ec)) {
        const fs::directory_entry& entry = *it;
        std::error_code fileEc;
        if (entry.path().extension() != ".json" || !entry.is_regular_file(fileEc)) continue;
        auto text = readFile(entry.path());
        if (!text) continue;
        auto p = profileFromJson(*text);
        if (p && safeId(p->id)) out.push_back(std::move(*p));
    }
    std::ranges::stable_sort(out, [](const EqProfile& a, const EqProfile& b) { return sortKey(a) < sortKey(b); });
    return out;
}

std::optional<EqProfile> EqStore::get(const std::string& id) const {
    for (EqProfile& p : list()) {
        if (p.id == id) return std::move(p);
    }
    return std::nullopt;
}

void EqStore::save(const EqProfile& profile) const {
    if (!safeId(profile.id)) throw std::invalid_argument("Bad EQ profile id " + profile.id);
    fs::create_directories(dir_);
    fs::path target = dir_ / (profile.id + ".json");
    fs::path tmp = dir_ / (profile.id + ".json.tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << profileToJson(profile);
        out.close();
        if (!out) {
            throw fs::filesystem_error("Cannot write EQ profile", tmp, std::make_error_code(std::errc::io_error));
        }
    }
    fs::rename(tmp, target);
}

void EqStore::remove(const std::string& id) const {
    if (!safeId(id)) return;
    std::error_code ec;
    fs::remove(dir_ / (id + ".json"), ec);
}

void EqStore::rename(const std::string& id, const std::string& name) const {
    if (auto p = get(id)) {
        p->name = name;
        save(*p);
    }
}

EqProfile EqStore::duplicate(const std::string& id) const {
    auto src = get(id);
    if (!src) throw std::runtime_error("No EQ profile " + id);
    EqProfile copy = *src;
    copy.id = EqProfile::newId();
    copy.name = src->name + " copy";
    save(copy);
    return copy;
}

}  // namespace apollo::services
