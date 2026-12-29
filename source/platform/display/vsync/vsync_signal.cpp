#include "platform/display/vsync/vsync_signal.hpp"

#include <algorithm>
#include <chrono>
#include <thread>

#include "log/log.hpp"

namespace akira::platform {

VsyncSignal::VsyncSignal()
{
    ViDisplay display{};
    if (const Result rc = viOpenDefaultDisplay(&display); R_FAILED(rc))
    {
        log::warning("[PACE] no display to time refreshes from (0x{:x}), using the clock", rc);
        return;
    }
    m_display = display;
    Event event{};
    if (const Result rc = viGetDisplayVsyncEvent(&*m_display, &event); R_FAILED(rc))
    {
        log::warning("[PACE] no refresh event (0x{:x}), using the clock", rc);
        return;
    }
    m_event = event;
}

VsyncSignal::~VsyncSignal()
{
    if (m_event)
        eventClose(&*m_event);
    if (m_display)
        viCloseDisplay(&*m_display);
}

auto VsyncSignal::signalledBefore(Clock::time_point deadline) -> bool
{
    if (!m_event)
    {
        std::this_thread::sleep_until(deadline);
        return false;
    }
    const auto left = std::max(std::chrono::nanoseconds{ 0 },
        std::chrono::duration_cast<std::chrono::nanoseconds>(deadline - Clock::now()));
    if (R_FAILED(eventWait(&*m_event, static_cast<u64>(left.count()))))
        return false;
    eventClear(&*m_event);
    return true;
}

auto VsyncSignal::await(play::RefreshClock& clock) -> Clock::time_point
{
    const Clock::time_point deadline = clock.deadline(Clock::now());
    while (signalledBefore(deadline))
    {
        if (const auto refresh = clock.signalled(Clock::now()))
            return *refresh;
    }
    return clock.missed();
}

}
