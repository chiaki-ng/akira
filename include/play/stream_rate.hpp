#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

namespace akira::play {

class StreamRate {
public:
    using Clock = std::chrono::steady_clock;

    [[nodiscard]] auto arrived(Clock::time_point now, std::uint32_t chosen) -> std::uint32_t;

private:
    static constexpr std::chrono::seconds window{ 1 };
    static constexpr std::uint32_t fewestAtSixty = 45;
    static constexpr std::uint32_t mostAtThirty = 35;
    static constexpr std::uint32_t fewestAtThirty = 20;
    static constexpr int windowsToSlowDown = 2;

    void judge();

    std::optional<Clock::time_point> windowStart;
    std::uint32_t frames = 0;
    std::uint32_t expected = 0;
    std::uint32_t measured = 0;
    int slowWindows = 0;
};

}
