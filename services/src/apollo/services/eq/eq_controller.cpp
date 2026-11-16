// SPDX-License-Identifier: AGPL-3.0-or-later
#include "apollo/services/eq/eq_controller.hpp"

#include <algorithm>
#include <utility>

#include "apollo/eq/eq_json.hpp"

namespace apollo::services {

namespace {

std::optional<std::string> idOf(const std::optional<EqProfile>& p) {
    return p ? std::optional<std::string>(p->id) : std::nullopt;
}

// EqProfile has no operator==; its JSON form covers every field.
bool same(const std::optional<EqProfile>& a, const std::optional<EqProfile>& b) {
    if (a.has_value() != b.has_value()) return false;
    return !a || profileToJson(*a) == profileToJson(*b);
}

}  // namespace

EqController::EqController(EqStore& store, EqSink& sink, std::optional<std::string> outputId, ConfigGetter config,
                           ConfigSaver saveConfig, QObject* parent)
    : QObject(parent),
      store_(store),
      sink_(sink),
      config_(std::move(config)),
      saveConfig_(std::move(saveConfig)),
      outputId_(std::move(outputId)),
      profiles_(store_.list()) {
    Config c = config_();
    enabled_ = c.eqEnabled;
    autoPreamp_ = c.eqAutoPreamp;
    refresh();
}

std::optional<EqProfile> EqController::resolve() const {
    Config c = config_();
    std::optional<std::string> id;
    if (outputId_) {
        if (auto it = c.eqBindings.find(*outputId_); it != c.eqBindings.end()) id = it->second;
    }
    if (!id) id = c.eqDefaultProfileId;
    if (!id) return std::nullopt;
    auto it = std::ranges::find(profiles_, *id, &EqProfile::id);
    if (it == profiles_.end()) return std::nullopt;
    return *it;
}

void EqController::refresh(bool announce) {
    std::optional<std::string> before = idOf(active_);
    std::optional<EqProfile> now = resolve();
    bool changed = !same(active_, now);
    active_ = now;
    if (changed) emit activeChanged();
    sink_.setEq(enabled_ ? now : std::nullopt, autoPreamp_);
    if (announce && idOf(now) != before) emit notice(now ? "EQ: " + now->name : "EQ: off for this output");
}

void EqController::reload() {
    profiles_ = store_.list();
    emit profilesChanged();
}

void EqController::setOutputId(const std::optional<std::string>& outputId) {
    if (outputId == outputId_) return;
    bool switched = outputId_.has_value();
    outputId_ = outputId;
    emit outputIdChanged();
    refresh(switched);
}

void EqController::setEnabled(bool on) {
    if (on != enabled_) {
        enabled_ = on;
        emit enabledChanged();
    }
    Config c = config_();
    c.eqEnabled = on;
    saveConfig_(c);
    refresh();
}

void EqController::setAutoPreamp(bool on) {
    if (on != autoPreamp_) {
        autoPreamp_ = on;
        emit autoPreampChanged();
    }
    Config c = config_();
    c.eqAutoPreamp = on;
    saveConfig_(c);
    refresh();
}

void EqController::bindToCurrentOutput(const std::optional<std::string>& id) {
    if (!outputId_) return setDefault(id);
    Config c = config_();
    if (id) {
        c.eqBindings[*outputId_] = *id;
    } else {
        c.eqBindings.erase(*outputId_);
    }
    saveConfig_(c);
    refresh();
}

void EqController::setDefault(const std::optional<std::string>& id) {
    Config c = config_();
    c.eqDefaultProfileId = id;
    saveConfig_(c);
    refresh();
}

void EqController::update(const EqProfile& profile) {
    store_.save(profile);
    for (EqProfile& p : profiles_) {
        if (p.id == profile.id) p = profile;
    }
    emit profilesChanged();
    if (idOf(active_) == profile.id) refresh();
}

std::optional<EqProfile> EqController::importText(const std::string& text, const std::string& name) {
    auto p = EqProfile::parse(text, name);
    if (!p) return std::nullopt;
    store_.save(*p);
    reload();
    return p;
}

void EqController::rename(const std::string& id, const std::string& name) {
    store_.rename(id, name);
    reload();
    refresh();
}

void EqController::duplicate(const std::string& id) {
    store_.duplicate(id);
    reload();
}

void EqController::remove(const std::string& id) {
    store_.remove(id);
    Config c = config_();
    std::erase_if(c.eqBindings, [&](const auto& binding) { return binding.second == id; });
    if (c.eqDefaultProfileId == id) c.eqDefaultProfileId.reset();
    saveConfig_(c);
    reload();
    refresh();
}

}  // namespace apollo::services
