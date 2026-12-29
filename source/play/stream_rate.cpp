#include "play/stream_rate.hpp"

namespace akira::play {

auto StreamRate::arrived(Clock::time_point now, std::uint32_t chosen) -> std::uint32_t
{
    if (chosen != expected)
    {
        expected = chosen;
        measured = chosen;
        windowStart.reset();
    }
    if (!windowStart || now - *windowStart >= window * 2)
    {
        windowStart = now;
        frames = 0;
        slowWindows = 0;
    }
    else if (now - *windowStart >= window)
    {
        judge();
        windowStart = now;
        frames = 0;
    }
    ++frames;
    return measured;
}

void StreamRate::judge()
{
    const bool slow = frames >= fewestAtThirty && frames <= mostAtThirty;
    slowWindows = slow ? slowWindows + 1 : 0;
    if (frames >= fewestAtSixty)
        measured = 60;
    else if (slowWindows >= windowsToSlowDown)
        measured = 30;
}

}
