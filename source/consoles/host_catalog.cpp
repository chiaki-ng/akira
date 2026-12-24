#include "consoles/host_catalog.hpp"
#include "consoles/console_settings.hpp"
#include "accounts/account_settings.hpp"
#include "settings/settings_store.hpp"
#include "log/log.hpp"

#include <algorithm>
#include <optional>
#include <utility>

namespace akira::consoles {

HostCatalog::HostCatalog(ConsoleSettings& consoles, accounts::AccountSettings& accounts, const app::AppSettings& app,
                         settings::SettingsStore& store, app::UiDispatcher& dispatcher, play::ChiakiCore& core)
    : consoles(consoles), accounts(accounts), app(app), store(store), dispatcher(dispatcher), core(core)
{
    for (auto& [name, record] : consoles.follow([this] { return persisted(); })) {
        auto host = std::make_unique<Host>(std::move(record), accounts, app, dispatcher, core);
        host->inConfig = true;
        hosts.insert_or_assign(name, std::move(host));
    }
}

HostCatalog::~HostCatalog()
{
    consoles.unfollow(persisted());
}

std::vector<HostRecord> HostCatalog::persisted()
{
    std::vector<HostRecord> records;
    records.reserve(hosts.size());
    for (const auto& [name, host] : hosts) {
        host->inConfig = true;
        HostRecord record = host->record();
        record.nickname = name;
        records.push_back(std::move(record));
    }
    return records;
}

std::vector<ConsoleFacts> HostCatalog::facts() const
{
    std::vector<ConsoleFacts> known;
    known.reserve(hosts.size());
    for (const auto& [name, host] : hosts) {
        if (!host) {
            log::error("Null host in hosts map for key: {}", name);
            continue;
        }
        ConsoleFacts facts = host->facts();
        facts.catalogName = name;
        known.push_back(std::move(facts));
    }
    return known;
}

Host* HostCatalog::getOrCreate(const std::string& name)
{
    auto [entry, created] = hosts.try_emplace(name);
    if (created)
        entry->second = std::make_unique<Host>(HostRecord{.nickname = name}, accounts, app, dispatcher, core);

    Host* host = entry->second.get();
    if (created && host->consoleId == 0)
        host->consoleId = consoles.claimConsoleId();
    return host;
}

void HostCatalog::remove(const std::string& name)
{
    hosts.erase(name);
}

void HostCatalog::removeActiveProfileRegistration(const std::string& name)
{
    auto it = hosts.find(name);
    if (it == hosts.end() || !it->second)
        return;

    it->second->removeRegistrationsForProfile(accounts.activeProfileId());
    it->second->dropManualProfile(accounts.activeProfileId());

    if (!holdsPairing(*it->second) && it->second->manualProfiles.empty())
        hosts.erase(it);
}

bool HostCatalog::holdsPairing(const Host& host) const
{
    if (!host.legacyRegistrations.empty())
        return true;
    if (!host.console || borrowsConsole(host))
        return false;
    const std::vector<accounts::Profile> profiles = accounts.profiles();
    return std::ranges::any_of(host.console->paired_accounts(), [&profiles](const libchiaking::AccountId& account) {
        return std::ranges::contains(profiles, std::optional(account), &accounts::Profile::account);
    });
}

bool HostCatalog::claimManualProfiles(Host& host) const
{
    if (!host.isManual() || !host.manualProfiles.empty())
        return false;
    for (const Registration& registration : host.legacyRegistrations)
        host.addManualProfile(registration.profileId);
    if (host.console && !borrowsConsole(host)) {
        for (const accounts::Profile& profile : accounts.profiles()) {
            if (profile.account && std::ranges::contains(host.console->paired_accounts(), *profile.account))
                host.addManualProfile(profile.id);
        }
    }
    if (host.manualProfiles.empty())
        return false;
    log::info("Manual console {} now belongs to {} profile(s)", host.getHostName(), host.manualProfiles.size());
    return true;
}

bool HostCatalog::borrowsConsole(const Host& host) const
{
    return host.isRemote() && host.hardwareId && std::ranges::any_of(hosts, [&host](const auto& entry) {
        return entry.second && !entry.second->isRemote() && entry.second->hardwareId == host.hardwareId;
    });
}

Host* HostCatalog::findAt(const std::string& address)
{
    const auto found = std::ranges::find_if(hosts, [&address](const auto& entry) {
        return entry.second && !entry.second->isRemote() && entry.second->getHostAddr() == address;
    });
    return found == hosts.end() ? nullptr : found->second.get();
}

void HostCatalog::forgetProfile(int64_t profileId)
{
    /*
     * Registrations are keyed by profile, so dropping the profile without them left the
     * rp keys behind forever. Deleting and re-pairing is the sanctioned way to change a
     * profile's mode, which makes this the common path rather than a rare one.
     */
    for (auto it = hosts.begin(); it != hosts.end();) {
        Host* host = it->second.get();
        if (!host) {
            ++it;
            continue;
        }
        host->removeRegistrationsForProfile(profileId);
        const bool owned = !host->manualProfiles.empty();
        host->dropManualProfile(profileId);
        if (owned && host->manualProfiles.empty() && !holdsPairing(*host))
            it = hosts.erase(it);
        else
            ++it;
    }
}

std::expected<void, HostCatalog::RenameRefusal> HostCatalog::rename(const std::string& oldName,
                                                                     const std::string& newName)
{
    auto it = hosts.find(oldName);
    if (it == hosts.end())
        return std::unexpected(RenameRefusal::Unknown);
    if (oldName == newName)
        return {};
    if (hosts.contains(newName))
        return std::unexpected(RenameRefusal::NameTaken);

    auto host = std::move(it->second);
    hosts.erase(it);
    host->hostName = newName;
    hosts[newName] = std::move(host);
    return {};
}

Host* HostCatalog::find(const std::string& name)
{
    const auto found = hosts.find(name);
    return found == hosts.end() ? nullptr : found->second.get();
}

Host* HostCatalog::findByDuid(const libchiaking::consoles::DeviceUid& duid)
{
    for (auto& [name, host] : hosts) {
        if (host && host->getRemoteDuid() == duid)
            return host.get();
    }
    return nullptr;
}

bool HostCatalog::adoptLegacyRegistrations(Host& host)
{
    namespace chiaki = libchiaking::consoles;
    if (!host.hardwareId || host.legacyRegistrations.empty())
        return false;
    const auto firmware = host.getFirmware();
    if (!firmware)
        return false;

    const std::string name = host.serverNickname.empty() ? host.hostName : host.serverNickname;
    chiaki::SavedConsole console{*host.hardwareId, *firmware,
        chiaki::ConsoleName::create(name, chiaki::ConsoleName::Source::pairing)
            .value_or(chiaki::ConsoleName::of(firmware->generation()))};
    if (auto address = chiaki::Host::create(host.getHostAddr(), firmware->generation()))
        console.last_address = std::move(address.value());

    std::vector<chiaki::SavedPairing> adopted;
    std::vector<int64_t> adoptedProfiles;
    for (const Registration& reg : host.legacyRegistrations) {
        std::optional<libchiaking::AccountId> account;
        accounts.readProfile(reg.profileId, [&account](const accounts::Profile& profile) {
            account = profile.account;
        });
        if (!account)
            continue;
        adopted.push_back(chiaki::SavedPairing{*account, *host.hardwareId, reg.keys.clone(),
            host.remoteDuid.uid()});
        adoptedProfiles.push_back(reg.profileId);
    }
    if (adopted.empty())
        return false;

    if (!consoles.pairings().adopt(std::move(console), std::move(adopted))) {
        log::error("Could not adopt the saved registrations of {}", host.hostName);
        return false;
    }
    std::erase_if(host.legacyRegistrations, [&adoptedProfiles](const Registration& reg) {
        return std::ranges::contains(adoptedProfiles, reg.profileId);
    });
    store.save();
    log::info("Adopted the saved registrations of {} into the core's pairings", host.hostName);
    return true;
}

}
