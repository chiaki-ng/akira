#pragma once

#include <cstdint>

#include "platform/video/deko3d/frame_generation_provider.hpp"

namespace akira::platform::deko3d {

class BlockMatchProvider final : public FrameGenerationProvider {
public:
    BlockMatchProvider(std::uint32_t motionHeight, std::uint32_t mostBetween);

    auto name() const -> std::string_view override { return "block matching"; }
    [[nodiscard]] auto create(GpuHost& gpu, ShaderSource& shaders, Size picture) const
        -> std::expected<std::unique_ptr<FrameGenerator>, Failure> override;

private:
    static constexpr std::uint32_t leastShrunk = 2;
    static constexpr std::uint32_t mostShrunk = 4;

    std::uint32_t m_motion_height;
    std::uint32_t m_most_between;
};

}
