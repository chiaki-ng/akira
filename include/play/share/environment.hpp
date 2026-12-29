#pragma once

#include <optional>
#include <string>
#include <vector>

#include <libchiaking/consoles_types.hpp>
#include <libchiaking/platform/platform.hpp>

namespace akira::play::share {

struct Environment {
    libchiaking::platform::NetworkProvider& lan;
    libchiaking::platform::ThreadingProvider& threading;
    const libchiaking::platform::ClockProvider& clock;
    libchiaking::platform::SecureRandomProvider& random;
    libchiaking::platform::CryptoProvider& crypto;
    libchiaking::consoles::HomeNetwork chosen{};
    std::vector<std::string> stunServers{};
    std::optional<libchiaking::platform::IpAddress> tunnel{};

    auto network() const -> libchiaking::platform::NetworkProvider& { return chosen.provider_or(lan); }

    auto sourceFor(const libchiaking::platform::IpAddress& peer) const -> libchiaking::platform::IpAddress
    {
        using libchiaking::platform::IpAddress;
        if (tunnel)
            return *tunnel;
        return peer.is_ipv6() ? IpAddress::any_ipv6() : IpAddress::any_ipv4();
    }
};

}
