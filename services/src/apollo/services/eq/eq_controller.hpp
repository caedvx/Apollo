// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QObject>
#include <QString>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "apollo/eq/eq_profile.hpp"
#include "apollo/services/config/config.hpp"
#include "apollo/services/eq/eq_sink.hpp"
#include "apollo/services/eq/eq_store.hpp"

namespace apollo::services {

/// Picks the active profile (the current output's binding, else the default) and pushes it to the sink.
/// Lives on the UI thread; connect OutputWatcher::outputChanged to setOutputId. A store or config write that
/// fails is reported through `notice`, never thrown.
class EqController : public QObject {
    Q_OBJECT

public:
    using ConfigGetter = std::function<Config()>;
    using ConfigSaver = std::function<void(const Config&)>;

    EqController(EqStore& store, EqSink& sink, std::optional<std::string> outputId, ConfigGetter config,
                 ConfigSaver saveConfig, QObject* parent = nullptr);

    const std::vector<EqProfile>& profiles() const { return profiles_; }
    const std::optional<EqProfile>& active() const { return active_; }
    bool enabled() const { return enabled_; }
    bool autoPreamp() const { return autoPreamp_; }
    const std::optional<std::string>& outputId() const { return outputId_; }

    /// A change from one known output to another announces the profile that now applies.
    void setOutputId(const std::optional<std::string>& outputId);
    void setEnabled(bool on);
    void setAutoPreamp(bool on);
    /// With no current output this sets the default instead. nullopt unbinds.
    void bindToCurrentOutput(const std::optional<std::string>& id);
    void setDefault(const std::optional<std::string>& id);
    void update(const EqProfile& profile);
    /// AutoEq text; nullopt when it doesn't parse.
    std::optional<EqProfile> importText(const std::string& text, const std::string& name);
    void rename(const std::string& id, const std::string& name);
    void duplicate(const std::string& id);
    /// Deletes the profile and drops every binding and default that pointed at it.
    void remove(const std::string& id);
    /// Reads the profiles, the on/off switches and the bindings again, after something else (an import) replaced
    /// them on disk, and pushes the profile that now applies.
    void reloadFromDisk();

signals:
    void profilesChanged();
    void activeChanged();
    void enabledChanged();
    void autoPreampChanged();
    void outputIdChanged();
    void notice(const QString& message);

private:
    std::optional<EqProfile> resolve() const;
    void refresh(bool announce = false);
    void reload();
    bool attempt(const QString& failure, const std::function<void()>& action);

    EqStore& store_;
    EqSink& sink_;
    ConfigGetter config_;
    ConfigSaver saveConfig_;
    std::optional<std::string> outputId_;
    std::vector<EqProfile> profiles_;
    std::optional<EqProfile> active_;
    bool enabled_;
    bool autoPreamp_;
};

}  // namespace apollo::services
