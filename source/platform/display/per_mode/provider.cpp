#include "platform/display/per_mode/provider.hpp"
#include "log/log.hpp"

#include <switch.h>

#include "app/boot_trace.hpp"

namespace akira::platform::per_mode
{

void PerModeDisplayProvider::prepare()
{
    app::BootTrace::stage("window size");
    if (const Result rc = nwindowSetModeDimensions(nwindowGetDefault(), 0, 0, 0, 0); R_FAILED(rc))
        log::warning("switch: per-mode window size refused (0x{:x}), drawing at the default window size", rc);
}

void PerModeDisplayProvider::streaming(bool active)
{
    const std::scoped_lock lock(m_mutex);
    m_streaming = active;
    if (active)
        requestStreamRate();
    else if (const Result rc = nwindowSetSwapInterval(nwindowGetDefault(), 1); R_FAILED(rc))
        log::warning("switch: menu refresh rate refused (0x{:x})", rc);
}

void PerModeDisplayProvider::swapIntervalChanged()
{
    const std::scoped_lock lock(m_mutex);
    if (m_streaming)
        requestStreamRate();
}

void PerModeDisplayProvider::requestStreamRate()
{
    if (const Result rc = nwindowSetFrameRates(nwindowGetDefault(), 0, 0, true); R_FAILED(rc))
        log::warning("switch: stream refresh rate refused (0x{:x})", rc);
}

auto PerModeDisplayProvider::awaitRefresh() -> Clock::time_point
{
    if (!m_vsync)
        m_vsync.emplace();
    if (m_refreshes_until_check == 0)
        checkRate();
    --m_refreshes_until_check;
    return m_vsync->await(m_clock);
}

void PerModeDisplayProvider::checkRate()
{
    m_refreshes_until_check = refreshesBetweenChecks;
    const std::optional<Screen> screen = askScreen();
    if (!screen || screen->rate == m_clock.rate())
        return;
    log::info("[PACE] the screen now refreshes at {} Hz (variable {})", screen->rate, screen->variable);
    m_clock.retime(screen->rate);
}

auto PerModeDisplayProvider::askScreen() -> std::optional<Screen>
{
    Vi2Display* display = nullptr;
    u32 rate = 0;
    bool variable = false;
    if (R_FAILED(nwindowGetVi2Display(nwindowGetDefault(), &display))
        || R_FAILED(vi2QueryDisplayRefreshRate(display, &rate, &variable)))
        return std::nullopt;
    return Screen{ .rate = rate, .variable = variable };
}

auto PerModeDisplayProvider::screenRate() -> std::optional<std::uint32_t>
{
    const std::scoped_lock lock(m_mutex);
    const Clock::time_point now = Clock::now();
    if (m_screen_asked && now - *m_screen_asked < screenRateAge)
        return m_screen_rate;
    m_screen_asked = now;
    m_screen_rate = askScreen().transform([](const Screen& screen) { return screen.rate; });
    return m_screen_rate;
}

}
