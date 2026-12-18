#pragma once

#include <compare>
#include <cstdint>
#include <optional>

namespace akira::accounts {

class ProfileId {
public:
    static constexpr auto create(std::int64_t value) noexcept -> std::optional<ProfileId>
    {
        if (value <= 0)
            return std::nullopt;
        return ProfileId(value);
    }

    constexpr auto value() const noexcept -> std::int64_t { return number; }

    friend constexpr auto operator<=>(const ProfileId&, const ProfileId&) noexcept = default;

private:
    constexpr explicit ProfileId(std::int64_t value) noexcept
        : number(value)
    {
    }

    std::int64_t number;
};

}
