#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

namespace akira::play {

class RefreshClock {
public:
    using Clock = std::chrono::steady_clock;

    explicit RefreshClock(std::uint32_t rate);

    void retime(std::uint32_t rate);
    auto rate() const -> std::uint32_t { return hertz; }
    auto deadline(Clock::time_point now) -> Clock::time_point;
    [[nodiscard]] auto signalled(Clock::time_point now) -> std::optional<Clock::time_point>;
    [[nodiscard]] auto missed() -> Clock::time_point;

private:
    static constexpr int gapBeforeRestart = 4;

    auto period() const -> Clock::duration;

    std::uint32_t hertz;
    std::optional<Clock::time_point> last;
};

}
