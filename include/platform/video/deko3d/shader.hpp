#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "platform/video/deko3d/gpu_host.hpp"

namespace akira::platform::deko3d {

class Shader {
public:
    [[nodiscard]] static auto load(GpuHost& gpu, std::span<const std::uint8_t> dksh) -> std::optional<Shader>;

    auto get() const -> const dk::Shader* { return &m_shader; }

private:
    struct Header {
        std::uint32_t magic;
        std::uint32_t headerSize;
        std::uint32_t controlSize;
        std::uint32_t codeSize;
        std::uint32_t programsOffset;
        std::uint32_t programCount;
    };

    Shader(GpuBuffer code, const dk::Shader& shader);

    GpuBuffer m_code;
    dk::Shader m_shader;
};

}
