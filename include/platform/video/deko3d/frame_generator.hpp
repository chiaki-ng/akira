#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

#include "platform/video/deko3d/planes.hpp"
#include "play/generation_timing.hpp"

namespace akira::platform::deko3d {

class FrameGenerator {
public:
    using StepNames = std::array<std::string_view, play::GenerationTiming::stepCount>;

    struct Between {
        std::reference_wrapper<const Planes> planes;
        std::reference_wrapper<dk::Fence> ready;
    };

    virtual ~FrameGenerator() = default;

    [[nodiscard]] virtual auto between(const Planes& earlier, const Planes& later, std::uint32_t count)
        -> std::vector<Between> = 0;
    [[nodiscard]] virtual auto takeCost() -> std::optional<play::GenerationTiming::Steps> = 0;
    virtual auto stepNames() const -> StepNames = 0;
    virtual void waitIdle() = 0;
};

}
