#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace akira::play {

enum class SwitchButton : uint64_t {
    A = 1ull << 0,
    B = 1ull << 1,
    X = 1ull << 2,
    Y = 1ull << 3,
    StickL = 1ull << 4,
    StickR = 1ull << 5,
    L = 1ull << 6,
    R = 1ull << 7,
    ZL = 1ull << 8,
    ZR = 1ull << 9,
    Plus = 1ull << 10,
    Minus = 1ull << 11,
    Left = 1ull << 12,
    Up = 1ull << 13,
    Right = 1ull << 14,
    Down = 1ull << 15,
    StickLLeft = 1ull << 16,
    StickLUp = 1ull << 17,
    StickLRight = 1ull << 18,
    StickLDown = 1ull << 19,
    StickRLeft = 1ull << 20,
    StickRUp = 1ull << 21,
    StickRRight = 1ull << 22,
    StickRDown = 1ull << 23,
    LeftSL = 1ull << 24,
    LeftSR = 1ull << 25,
    RightSL = 1ull << 26,
    RightSR = 1ull << 27,
};

constexpr uint64_t bits(SwitchButton button)
{
    return static_cast<uint64_t>(button);
}

inline constexpr std::array switchButtonNames{
    std::pair{ SwitchButton::A, std::string_view("A") },
    std::pair{ SwitchButton::B, std::string_view("B") },
    std::pair{ SwitchButton::X, std::string_view("X") },
    std::pair{ SwitchButton::Y, std::string_view("Y") },
    std::pair{ SwitchButton::L, std::string_view("L") },
    std::pair{ SwitchButton::R, std::string_view("R") },
    std::pair{ SwitchButton::ZL, std::string_view("ZL") },
    std::pair{ SwitchButton::ZR, std::string_view("ZR") },
    std::pair{ SwitchButton::Plus, std::string_view("Plus") },
    std::pair{ SwitchButton::Minus, std::string_view("Minus") },
    std::pair{ SwitchButton::StickL, std::string_view("L Stick") },
    std::pair{ SwitchButton::StickR, std::string_view("R Stick") },
    std::pair{ SwitchButton::LeftSL, std::string_view("SL(L)") },
    std::pair{ SwitchButton::LeftSR, std::string_view("SR(L)") },
    std::pair{ SwitchButton::RightSL, std::string_view("SL(R)") },
    std::pair{ SwitchButton::RightSR, std::string_view("SR(R)") },
    std::pair{ SwitchButton::Up, std::string_view("D-Up") },
    std::pair{ SwitchButton::Down, std::string_view("D-Down") },
    std::pair{ SwitchButton::Left, std::string_view("D-Left") },
    std::pair{ SwitchButton::Right, std::string_view("D-Right") },
    std::pair{ SwitchButton::StickLUp, std::string_view("LS-Up") },
    std::pair{ SwitchButton::StickLDown, std::string_view("LS-Down") },
    std::pair{ SwitchButton::StickLLeft, std::string_view("LS-Left") },
    std::pair{ SwitchButton::StickLRight, std::string_view("LS-Right") },
    std::pair{ SwitchButton::StickRUp, std::string_view("RS-Up") },
    std::pair{ SwitchButton::StickRDown, std::string_view("RS-Down") },
    std::pair{ SwitchButton::StickRLeft, std::string_view("RS-Left") },
    std::pair{ SwitchButton::StickRRight, std::string_view("RS-Right") },
};

constexpr auto nameOf(SwitchButton button) -> std::optional<std::string_view>
{
    const auto found = std::ranges::find(switchButtonNames, button, &std::pair<SwitchButton, std::string_view>::first);
    return found == switchButtonNames.end() ? std::nullopt : std::optional(found->second);
}

constexpr auto switchButtonNamed(std::string_view name) -> std::optional<SwitchButton>
{
    const auto found = std::ranges::find(switchButtonNames, name, &std::pair<SwitchButton, std::string_view>::second);
    return found == switchButtonNames.end() ? std::nullopt : std::optional(found->first);
}

}
