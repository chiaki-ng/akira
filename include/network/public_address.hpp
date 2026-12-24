#pragma once

#include <libchiaking/platform/platform.hpp>

namespace akira::network {

class PublicAddress {
public:
    static auto reachable(const libchiaking::platform::IpAddress& address) -> bool;
};

}
