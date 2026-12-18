#include "play/touchpad_area.hpp"

#include <array>

namespace akira::play {

TouchpadArea::TouchpadArea(std::int16_t maxX, std::int16_t maxY)
    : m_max_x(maxX)
    , m_max_y(maxY)
{
}

auto TouchpadArea::dualShock4() -> TouchpadArea
{
    return TouchpadArea(1920, 942);
}

auto TouchpadArea::dualSense() -> TouchpadArea
{
    return TouchpadArea(1919, 1079);
}

auto TouchpadArea::forConsole(bool ps5) -> TouchpadArea
{
    return ps5 ? dualSense() : dualShock4();
}

auto TouchpadArea::fromScreen(std::uint32_t x, std::uint32_t y, std::uint32_t screenWidth,
    std::uint32_t screenHeight) const -> Point
{
    return Point{
        .x = static_cast<std::uint16_t>(x * (static_cast<float>(m_max_x) / static_cast<float>(screenWidth))),
        .y = static_cast<std::uint16_t>(y * (static_cast<float>(m_max_y) / static_cast<float>(screenHeight))),
    };
}

auto TouchpadArea::swipe(std::size_t direction) const -> Stroke
{
    const std::int16_t midX = static_cast<std::int16_t>(m_max_x / 2);
    const std::int16_t midY = static_cast<std::int16_t>(m_max_y / 2);
    const std::array<Stroke, 4> strokes{{
        { midX, m_max_y, midX, 0 },
        { midX, 0, midX, m_max_y },
        { m_max_x, midY, 0, midY },
        { 0, midY, m_max_x, midY },
    }};
    return strokes[direction];
}

}
