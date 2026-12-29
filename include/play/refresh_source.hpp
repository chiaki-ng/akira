#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

namespace akira::play {

class RefreshSource {
public:
    using Clock = std::chrono::steady_clock;

    virtual ~RefreshSource() = default;

    virtual auto refreshRate() const -> std::uint32_t = 0;
    [[nodiscard]] virtual auto awaitRefresh() -> Clock::time_point = 0;
};

}
