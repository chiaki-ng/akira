#pragma once

#include <cstdint>
#include <format>
#include <optional>

namespace akira::play {

class TouchId {
public:
    explicit constexpr TouchId(std::uint8_t value) noexcept : m_value(value) {}

    constexpr auto value() const noexcept -> std::uint8_t { return m_value; }

    friend constexpr auto operator==(TouchId, TouchId) noexcept -> bool = default;

private:
    std::uint8_t m_value;
};

}

template <>
struct std::formatter<akira::play::TouchId> : std::formatter<unsigned> {
    template <typename Context>
    auto format(akira::play::TouchId id, Context& context) const
    {
        return std::formatter<unsigned>::format(id.value(), context);
    }
};

template <>
struct std::formatter<std::optional<akira::play::TouchId>> : std::formatter<int> {
    template <typename Context>
    auto format(std::optional<akira::play::TouchId> id, Context& context) const
    {
        return std::formatter<int>::format(id ? static_cast<int>(id->value()) : -1, context);
    }
};
