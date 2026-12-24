#pragma once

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

    auto network() const -> libchiaking::platform::NetworkProvider& { return chosen.provider_or(lan); }
};

}
