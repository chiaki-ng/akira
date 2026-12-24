#include "consoles/console_actions.hpp"

#include <cstdlib>
#include <utility>

#include "accounts/account_settings.hpp"
#include "consoles/console_address.hpp"
#include "consoles/console_entry.hpp"
#include "consoles/host_catalog.hpp"
#include "log/log.hpp"
#include "play/chiaki_core.hpp"
#include "settings/developer_settings.hpp"
#include "settings/settings_store.hpp"

namespace akira::consoles {

ConsoleActions::ConsoleActions(HostCatalog& hosts, settings::SettingsStore& store,
                               const accounts::AccountSettings& accounts, const settings::DeveloperSettings& developer,
                               network::WireGuardManager& wireGuard, play::ChiakiCore& core)
    : hosts(hosts)
    , store(store)
    , accounts(accounts)
    , developer(developer)
    , wireGuard(wireGuard)
    , core(core)
{
}

std::optional<PsnIdentity::Missing> ConsoleActions::missingIdentity(const Host& host) const
{
    return PsnIdentity(accounts.psnAccountId(), accounts.psnOnlineId()).missingFor(host.needsAccountId());
}

bool ConsoleActions::wake(Host& host)
{
    log::info("Wake {}", host.getHostName());
    return static_cast<bool>(host.wake(wireGuard));
}

auto ConsoleActions::registerWithPin(Host& host, const std::string& pin, Host::PairingCallback done) -> RegisterStart
{
    auto parsed = libchiaking::consoles::PairingPin::parse(pin);
    if (!parsed)
        return std::unexpected(RegisterRefusal::invalidPin);
    return host.registerHost(std::move(*parsed), keepingPairing(host, std::move(done)));
}

auto ConsoleActions::registerOverInternet(Host& host, Host::PairingStageCallback stage, Host::PairingCallback done)
    -> RegisterStart
{
    return host.registerOverInternet(std::move(stage), keepingPairing(host, std::move(done)));
}

void ConsoleActions::cancelRegistration(Host& host)
{
    host.cancelRegistration();
}

Host::PairingCallback ConsoleActions::keepingPairing(Host& host, Host::PairingCallback done)
{
    return [target = &host, saved = &store, done = std::move(done)](Host::PairingOutcome outcome) {
        if (outcome == Host::PairingOutcome::Paired) {
            target->setNeedsLink(false);
            saved->save();
        }
        done(outcome);
    };
}

std::expected<std::string, ConsoleActions::LinkRefusal> ConsoleActions::link(Host& remote, const std::string& localName)
{
    Host* local = hosts.find(localName);
    if (!local)
        return std::unexpected(LinkRefusal::NoLocal);

    const std::string remoteName = ConsoleEntry(remote.facts(), false).displayName();
    if (auto renamed = hosts.rename(localName, remoteName); !renamed)
        return std::unexpected(renamed.error() == HostCatalog::RenameRefusal::NameTaken ? LinkRefusal::NameTaken
                                                                                         : LinkRefusal::NoLocal);
    remote.copyRegistrationFrom(local);
    remote.setNeedsLink(false);
    local->copyRemoteDuidFrom(remote);
    store.save();
    return remoteName;
}

void ConsoleActions::setConsolePin(Host& host, std::optional<libchiaking::AccessCode> pin)
{
    host.setConsolePin(std::move(pin));
    store.save();
}

std::expected<ConsoleActions::AddressChange, Host::AddressRefusal> ConsoleActions::moveTo(Host& host,
                                                                                         const std::string& text)
{
    if (text.empty() || text == host.getHostAddr())
        return AddressChange::Unchanged;
    if (!ConsoleAddress::parse(text))
        return std::unexpected(Host::AddressRefusal::Invalid);
    if (auto moved = host.moveTo(text); !moved)
        return std::unexpected(moved.error());
    store.save();
    return AddressChange::Moved;
}

TakionPinChoice ConsoleActions::takionPins(const Host& host) const
{
    return TakionPinChoice(host.pinnableTakionVersions(), host.getPinnedTakionVersion(),
                           developer.takionVersion(host.isPS5() ? settings::TakionTarget::PS5
                                                                : settings::TakionTarget::PS4));
}

void ConsoleActions::pinTakion(Host& host, std::optional<std::uint32_t> version)
{
    host.pinTakionVersion(version);
    store.save();
}

void ConsoleActions::chooseCodec(Host& host, std::optional<libchiaking::media::VideoCodec> codec)
{
    host.chooseCodec(codec);
    store.save();
}

void ConsoleActions::remove(const std::string& name)
{
    auto* signedIn = core.accounts();
    Host* const target = hosts.find(name);
    if (signedIn && target && target->getConsole() && !hosts.borrowsConsole(*target)) {
        if (const auto user = signedIn->activeUser()) {
            if (!core.chiaki().consoles().unpair(user->account_id(), *target->getConsole()))
                log::error("Could not forget the pairing with {}", name);
        }
    }
    hosts.removeActiveProfileRegistration(name);
    store.save();
}

std::expected<std::string, ConsoleActions::ManualRefusal> ConsoleActions::addManual(
    const std::string& name, const std::string& address, libchiaking::consoles::Generation generation)
{
    if (name.empty())
        return std::unexpected(ManualRefusal::NoName);
    if (address.empty())
        return std::unexpected(ManualRefusal::NoAddress);
    if (!ConsoleAddress::parse(address))
        return std::unexpected(ManualRefusal::InvalidAddress);
    if (Host* existing = hosts.findAt(address)) {
        log::info("{} is already known as {}", address, existing->getHostName());
        if (existing->isManual()) {
            existing->addManualProfile(accounts.activeProfileId());
            store.save();
        }
        return existing->getHostName();
    }
    if (hosts.entries().contains(name))
        return std::unexpected(ManualRefusal::DuplicateName);

    Host* host = hosts.getOrCreate(name);
    host->setHostType(HostType::Manual);
    host->addManualProfile(accounts.activeProfileId());
    host->setHostAddr(address);
    host->setDiscovered(true);
    host->setFirmware(Host::Firmware::newest(generation));
    store.save();

    log::info("Added host: {} at {}", name, address);
    return name;
}

}
