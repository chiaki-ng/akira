#pragma once

#include <cstdint>
#include <optional>

#include "platform/display/provider.hpp"
#include "platform/display/vsync/vsync_signal.hpp"
#include "play/refresh_clock.hpp"

namespace akira::platform::fixed
{

class FixedDisplayProvider final : public DisplayProvider
{
public:
    void prepare() override {}
    void streaming(bool) override {}
    void swapIntervalChanged() override {}
    [[nodiscard]] auto screenRate() -> std::optional<std::uint32_t> override { return m_clock.rate(); }

    auto refreshRate() const -> std::uint32_t override { return m_clock.rate(); }
    [[nodiscard]] auto awaitRefresh() -> Clock::time_point override;

private:
    play::RefreshClock m_clock{ 60 };
    std::optional<VsyncSignal> m_vsync;
};

}
