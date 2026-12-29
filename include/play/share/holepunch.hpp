#pragma once

#include <optional>

#include <libchiaking/platform/platform.hpp>

namespace akira::play::share {

struct Holepunch {
    enum class Address { Asking, Known, Unknown };
    enum class Call { None, Calling, Unanswered };

    Address address = Address::Asking;
    std::optional<libchiaking::platform::SocketEndpoint> seen;
    bool portsDiffer = false;
    Call call = Call::None;

    friend bool operator==(const Holepunch&, const Holepunch&) = default;
};

}
