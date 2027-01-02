#include "play/screen_delay.hpp"

#include <utility>

namespace akira::play {

void ScreenDelay::taken(Clock::time_point arrived)
{
    waiting = arrived;
}

void ScreenDelay::shown(Clock::time_point now)
{
    const std::optional<Clock::time_point> arrived = std::exchange(waiting, std::nullopt);
    if (!arrived || now - *arrived > longestCounted)
        return;
    average.add(now - *arrived);
}

}
