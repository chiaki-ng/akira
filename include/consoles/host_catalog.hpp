#pragma once

#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "consoles/console_facts.hpp"
#include "consoles/host.hpp"

namespace akira::accounts {
class AccountSettings;
}

namespace akira::app {
class AppSettings;
}

namespace akira::play {
class ChiakiCore;
}

namespace akira::settings {
class SettingsStore;
}

namespace akira::consoles {

class ConsoleSettings;

class HostCatalog {
public:
    using Hosts = std::map<std::string, std::unique_ptr<Host>>;
    enum class RenameRefusal { Unknown, NameTaken };

    HostCatalog(ConsoleSettings& consoles, accounts::AccountSettings& accounts, const app::AppSettings& app,
                settings::SettingsStore& store, app::UiDispatcher& dispatcher, play::ChiakiCore& core);
    ~HostCatalog();

    HostCatalog(const HostCatalog&) = delete;
    HostCatalog& operator=(const HostCatalog&) = delete;

    Hosts& entries() { return hosts; }
    std::vector<ConsoleFacts> facts() const;
    Host* getOrCreate(const std::string& name);
    Host* find(const std::string& name);
    Host* findByDuid(const libchiaking::consoles::DeviceUid& duid);
    Host* findAt(const std::string& address);
    bool borrowsConsole(const Host& host) const;
    void remove(const std::string& name);
    [[nodiscard]] std::expected<void, RenameRefusal> rename(const std::string& oldName, const std::string& newName);
    void removeActiveProfileRegistration(const std::string& name);
    void forgetProfile(int64_t profileId);
    bool adoptLegacyRegistrations(Host& host);
    bool claimManualProfiles(Host& host) const;

private:
    std::vector<HostRecord> persisted();
    bool holdsPairing(const Host& host) const;

    ConsoleSettings& consoles;
    accounts::AccountSettings& accounts;
    const app::AppSettings& app;
    settings::SettingsStore& store;
    app::UiDispatcher& dispatcher;
    play::ChiakiCore& core;
    Hosts hosts;
};

}
