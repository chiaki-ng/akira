#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>

#include "platform/display/provider.hpp"
#include "platform/display/vsync/vsync_signal.hpp"
#include "play/refresh_clock.hpp"

namespace akira::platform::per_mode
{

class PerModeDisplayProvider final : public DisplayProvider
{
public:
    void prepare() override;
    void streaming(bool active) override;
    void swapIntervalChanged() override;
    [[nodiscard]] auto screenRate() -> std::optional<std::uint32_t> override;

    auto refreshRate() const -> std::uint32_t override { return m_clock.rate(); }
    [[nodiscard]] auto awaitRefresh() -> Clock::time_point override;

private:
    struct Screen {
        std::uint32_t rate;
        bool variable;
    };

    static constexpr std::uint32_t refreshesBetweenChecks = 30;
    static constexpr std::chrono::milliseconds screenRateAge{ 500 };

    static void requestStreamRate();
    [[nodiscard]] static auto askScreen() -> std::optional<Screen>;
    void checkRate();

    std::mutex m_mutex;
    bool m_streaming = false;
    std::optional<std::uint32_t> m_screen_rate;
    std::optional<Clock::time_point> m_screen_asked;
    play::RefreshClock m_clock{ 60 };
    std::optional<VsyncSignal> m_vsync;
    std::uint32_t m_refreshes_until_check = 0;
};

}
