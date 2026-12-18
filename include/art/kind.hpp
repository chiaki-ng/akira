#pragma once

#include <array>
#include <cstdint>

namespace akira::art {

enum class Kind : std::uint8_t {
    cover,
    banner_background,
    banner_hero,
    banner_logo,
    trophy_icon,
    avatar,
    project_logo,
};

inline constexpr std::array everyKind{ Kind::cover, Kind::banner_background, Kind::banner_hero, Kind::banner_logo,
    Kind::trophy_icon, Kind::avatar, Kind::project_logo };

}
