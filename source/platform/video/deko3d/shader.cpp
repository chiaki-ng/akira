#include "platform/video/deko3d/shader.hpp"

#include <algorithm>
#include <cstring>

namespace akira::platform::deko3d {

auto Shader::load(GpuHost& gpu, std::span<const std::uint8_t> dksh) -> std::optional<Shader>
{
    Header header{};
    if (dksh.size() < sizeof(header))
        return std::nullopt;
    std::memcpy(&header, dksh.data(), sizeof(header));
    if (dksh.size() < std::size_t{header.controlSize} + header.codeSize)
        return std::nullopt;

    auto code = gpu.allocate(GpuBuffer::Kind::code, header.codeSize, DK_SHADER_CODE_ALIGNMENT);
    if (!code)
        return std::nullopt;

    const auto source = dksh.subspan(header.controlSize, header.codeSize);
    std::ranges::copy(std::as_bytes(source), code->cpuBytes().begin());

    dk::Shader shader;
    dk::ShaderMaker{code->memblock(), code->offset()}
        .setControl(dksh.data())
        .setProgramId(0)
        .initialize(shader);
    return Shader{std::move(*code), shader};
}

Shader::Shader(GpuBuffer code, const dk::Shader& shader)
    : m_code(std::move(code))
    , m_shader(shader)
{
}

}
