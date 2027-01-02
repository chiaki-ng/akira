#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>

#include "platform/video/deko3d/frame_generator.hpp"

namespace akira::platform::deko3d {

class GpuHost;
class ShaderSource;

class FrameGenerationProvider {
public:
    enum class Failure : std::uint8_t {
        shader,
        memory,
    };

    struct Size {
        std::uint32_t width;
        std::uint32_t height;
    };

    virtual ~FrameGenerationProvider() = default;

    virtual auto name() const -> std::string_view = 0;
    [[nodiscard]] virtual auto create(GpuHost& gpu, ShaderSource& shaders, Size picture) const
        -> std::expected<std::unique_ptr<FrameGenerator>, Failure> = 0;
};

}
