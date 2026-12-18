#pragma once

#include <cstddef>
#include <cstdint>

namespace akira::play {

class TouchpadArea {
public:
    struct Point {
        std::uint16_t x;
        std::uint16_t y;

        friend bool operator==(const Point&, const Point&) = default;
    };

    struct Stroke {
        std::int16_t startX;
        std::int16_t startY;
        std::int16_t endX;
        std::int16_t endY;

        friend bool operator==(const Stroke&, const Stroke&) = default;
    };

    static auto dualShock4() -> TouchpadArea;
    static auto dualSense() -> TouchpadArea;
    static auto forConsole(bool ps5) -> TouchpadArea;

    auto fromScreen(std::uint32_t x, std::uint32_t y, std::uint32_t screenWidth, std::uint32_t screenHeight) const
        -> Point;
    auto swipe(std::size_t direction) const -> Stroke;

    friend bool operator==(const TouchpadArea&, const TouchpadArea&) = default;

private:
    TouchpadArea(std::int16_t maxX, std::int16_t maxY);

    std::int16_t m_max_x;
    std::int16_t m_max_y;
};

}
