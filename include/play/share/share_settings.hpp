#pragma once

#include <string>

#include "settings/section.hpp"

namespace akira::settings {
class SettingsStore;
}

namespace akira::play::share {

class ShareSettings final : public settings::Section {
public:
    explicit ShareSettings(settings::SettingsStore& store);
    ~ShareSettings() override;

    ShareSettings(const ShareSettings&) = delete;
    ShareSettings& operator=(const ShareSettings&) = delete;

    void write(toml::table& config) const override;

    auto lastHost() const -> const std::string& { return host; }
    void setLastHost(std::string address) { host = std::move(address); }

private:
    settings::SettingsStore& store;
    std::string host;
};

}
