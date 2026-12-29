#pragma once

#include <atomic>
#include <chrono>

namespace akira::play {

class RunningAverage {
public:
    void add(std::chrono::nanoseconds sample)
    {
        const float newest = std::chrono::duration<float, std::milli>(sample).count();
        const float before = milliseconds();
        average.store(before > 0.0F ? before + (newest - before) * newestShare : newest, std::memory_order_relaxed);
    }

    auto milliseconds() const -> float { return average.load(std::memory_order_relaxed); }

private:
    static constexpr float newestShare = 0.1F;

    std::atomic<float> average{ 0.0F };
};

}
