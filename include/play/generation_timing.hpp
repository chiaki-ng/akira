#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace akira::play {

class GenerationTiming {
public:
    using Cost = std::chrono::nanoseconds;

    static constexpr std::size_t stepCount = 4;
    using Steps = std::array<Cost, stepCount>;

    struct Summary {
        Steps steps{};
        Cost average{};
        Cost longest{};
    };

    static constexpr std::uint32_t window = 120;

    [[nodiscard]] auto measured(const Steps& steps) -> std::optional<Summary>;

private:
    Summary sums;
    std::uint32_t seen = 0;
};

}
