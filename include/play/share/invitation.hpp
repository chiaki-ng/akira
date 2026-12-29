#pragma once

#include <libchiaking/platform/platform.hpp>

#include "play/share/join_code.hpp"

namespace akira::play::share {

struct Invitation {
    libchiaking::platform::SocketEndpoint host;
    JoinCode code;

    auto clone() const -> Invitation { return Invitation{ .host = host, .code = code.clone() }; }
};

}
