#pragma once

#include <string>

#include "settings/section.hpp"

namespace akira::settings {
class SettingsStore;
}

namespace akira::play {

class NetCoopSettings final : public settings::Section {
public:
    explicit NetCoopSettings(settings::SettingsStore& store);
    ~NetCoopSettings() override;

    NetCoopSettings(const NetCoopSettings&) = delete;
    NetCoopSettings& operator=(const NetCoopSettings&) = delete;

    void write(toml::table& config) const override;

private:
    void read(const toml::table& config);

    settings::SettingsStore& store;
};

} // namespace akira::play
