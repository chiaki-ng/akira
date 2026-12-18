#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <string>

#include <libchiaking/consoles.hpp>

#include "consoles/host.hpp"
#include "consoles/psn_identity.hpp"
#include "consoles/takion_pin_choice.hpp"

namespace akira::accounts {
class AccountSettings;
}

namespace akira::network {
class WireGuardManager;
}

namespace akira::play {
class ChiakiCore;
}

namespace akira::settings {
class DeveloperSettings;
class SettingsStore;
}

namespace akira::consoles {

class HostCatalog;

class ConsoleActions {
public:
    enum class AddressChange { Unchanged, Moved };
    enum class ManualRefusal { NoName, NoAddress, InvalidAddress, DuplicateName };
    enum class LinkRefusal { NoLocal, NameTaken };

    ConsoleActions(HostCatalog& hosts, settings::SettingsStore& store, const accounts::AccountSettings& accounts,
                   const settings::DeveloperSettings& developer, network::WireGuardManager& wireGuard,
                   play::ChiakiCore& core);

    std::optional<PsnIdentity::Missing> missingIdentity(const Host& host) const;
    [[nodiscard]] bool wake(Host& host);
    [[nodiscard]] auto registerWithPin(Host& host, const std::string& pin, Host::PairingCallback done) -> RegisterStart;
    [[nodiscard]] auto registerOverInternet(Host& host, Host::PairingStageCallback stage,
                                                         Host::PairingCallback done) -> RegisterStart;
    void cancelRegistration(Host& host);
    [[nodiscard]] std::expected<std::string, LinkRefusal> link(Host& remote, const std::string& localName);
    void setConsolePin(Host& host, std::optional<libchiaking::AccessCode> pin);
    [[nodiscard]] std::expected<AddressChange, Host::AddressRefusal> moveTo(Host& host, const std::string& text);
    TakionPinChoice takionPins(const Host& host) const;
    void pinTakion(Host& host, std::optional<std::uint32_t> version);
    void chooseCodec(Host& host, std::optional<libchiaking::media::VideoCodec> codec);
    void remove(const std::string& name);
    [[nodiscard]] std::expected<std::string, ManualRefusal> addManual(const std::string& name, const std::string& address,
                                                               libchiaking::consoles::Generation generation);

private:
    Host::PairingCallback keepingPairing(Host& host, Host::PairingCallback done);

    HostCatalog& hosts;
    settings::SettingsStore& store;
    const accounts::AccountSettings& accounts;
    const settings::DeveloperSettings& developer;
    network::WireGuardManager& wireGuard;
    play::ChiakiCore& core;
};

}
