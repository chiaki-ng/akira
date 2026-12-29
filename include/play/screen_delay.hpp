#pragma once

#include <chrono>
#include <optional>

#include "play/running_average.hpp"

namespace akira::play {

class ScreenDelay {
public:
    using Clock = std::chrono::steady_clock;

    static constexpr std::chrono::milliseconds longestCounted{ 500 };

    void taken(Clock::time_point arrived);
    void shown(Clock::time_point now);
    auto milliseconds() const -> float { return average.milliseconds(); }

private:
    std::optional<Clock::time_point> waiting;
    RunningAverage average;
};

}
