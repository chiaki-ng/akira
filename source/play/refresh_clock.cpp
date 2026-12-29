#include "play/refresh_clock.hpp"

#include <algorithm>

namespace akira::play {

RefreshClock::RefreshClock(std::uint32_t rate)
    : hertz(std::max(rate, 1U))
{
}

void RefreshClock::retime(std::uint32_t rate)
{
    hertz = std::max(rate, 1U);
}

auto RefreshClock::period() const -> Clock::duration
{
    return std::chrono::duration_cast<Clock::duration>(std::chrono::seconds{ 1 }) / hertz;
}

auto RefreshClock::deadline(Clock::time_point now) -> Clock::time_point
{
    if (!last || now - *last > period() * gapBeforeRestart)
        last = now;
    return *last + period() * 5 / 4;
}

auto RefreshClock::signalled(Clock::time_point now) -> std::optional<Clock::time_point>
{
    if (last && now - *last < period() / 2)
        return std::nullopt;
    last = now;
    return now;
}

auto RefreshClock::missed() -> Clock::time_point
{
    last = last.value_or(Clock::now()) + period();
    return *last;
}

}
