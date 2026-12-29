#include "platform/video/deko3d/shader_source.hpp"
#include "log/log.hpp"

#include <fstream>
#include <iterator>
#include <utility>

#include "util/text_format.hpp"

namespace akira::platform::deko3d
{

ShaderSource::ShaderSource(std::string directory)
    : m_directory(std::move(directory))
{
}

std::string_view ShaderSource::stem(StaticShader shader)
{
    switch (shader)
    {
    case StaticShader::VideoVertex: return "video_vsh";
    case StaticShader::OverlayVertex: return "overlay_vsh";
    case StaticShader::OverlayFragment: return "overlay_fsh";
    case StaticShader::BorderFragment: return "border_fsh";
    }
    return {};
}

std::string_view ShaderSource::stem(GeneratorShader shader)
{
    switch (shader)
    {
    case GeneratorShader::Shrink: return "shrink";
    case GeneratorShader::Search: return "search";
    case GeneratorShader::Settle: return "settle";
    case GeneratorShader::Choose: return "choose";
    case GeneratorShader::BuildLuma: return "build_luma";
    case GeneratorShader::BuildChroma: return "build_chroma";
    }
    return {};
}

std::optional<ShaderSource::Code> ShaderSource::load(GeneratorShader shader)
{
    const auto contents = readFile(akira::text::format("{}/framegen/{}.dksh", m_directory, stem(shader)));
    if (!contents)
        return std::nullopt;
    return Code(contents->begin(), contents->end());
}

bool ShaderSource::isVertex(StaticShader shader)
{
    return shader == StaticShader::VideoVertex || shader == StaticShader::OverlayVertex;
}

std::optional<std::string> ShaderSource::readFile(const std::string& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        log::error("Failed to open shader file: {}", path);
        return std::nullopt;
    }
    std::string contents{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    if (contents.empty())
    {
        log::error("Shader file is empty: {}", path);
        return std::nullopt;
    }
    return contents;
}

}
