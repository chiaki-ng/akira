#pragma once

#include <optional>

#include <switch.h>

#include "play/refresh_clock.hpp"

namespace akira::platform {

class VsyncSignal {
public:
    using Clock = play::RefreshClock::Clock;

    VsyncSignal();
    ~VsyncSignal();
    VsyncSignal(const VsyncSignal&) = delete;
    VsyncSignal& operator=(const VsyncSignal&) = delete;

    [[nodiscard]] auto await(play::RefreshClock& clock) -> Clock::time_point;

private:
    [[nodiscard]] auto signalledBefore(Clock::time_point deadline) -> bool;

    std::optional<ViDisplay> m_display;
    std::optional<Event> m_event;
};

}
