#pragma once

#include <cstddef>
#include <optional>
#include <span>

#include <libchiaking/platform/platform.hpp>
#include <libchiaking/play_types.hpp>

#include "play/share/datagram.hpp"
#include "play/share/join_code.hpp"

namespace akira::play::share {

class JoinKey {
public:
    static auto stretch(libchiaking::platform::CryptoProvider& crypto, const JoinCode& code, const Nonce& host)
        -> std::optional<JoinKey>;

    auto secret() const -> std::span<const std::byte> { return key.span(); }

private:
    using Key = libchiaking::SecretArray<32>;

    static constexpr libchiaking::platform::ScryptParameters cost{ 16384, 8, 1 };

    explicit JoinKey(Key key)
        : key(std::move(key))
    {
    }

    Key key;
};

}
