#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <libchiaking/play_types.hpp>
#include <libchiaking/platform/platform.hpp>

namespace akira::play::share {

class JoinCode {
public:
    static constexpr std::size_t length = 8;

    static auto generate(libchiaking::platform::SecureRandomProvider& random) -> std::optional<JoinCode>;
    static auto parse(std::string_view typed) -> std::optional<JoinCode>;

    auto clone() const -> JoinCode { return JoinCode(symbols.clone()); }
    auto secret() const -> std::span<const std::byte> { return std::as_bytes(symbols.span()); }
    auto shown() const -> std::string;

private:
    using Symbols = libchiaking::SecretArray<length, char>;

    static constexpr std::string_view alphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";

    explicit JoinCode(Symbols symbols)
        : symbols(std::move(symbols))
    {
    }

    Symbols symbols;
};

}
