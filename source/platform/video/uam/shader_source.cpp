#include "platform/video/uam/shader_source.hpp"
#include "log/log.hpp"

#include <cstdlib>
#include <format>
#include <utility>
#include <memory>

#include <uam.h>

#include "play/stream_settings.hpp"
#include "util/text_format.hpp"

namespace akira::platform::uam
{

UamShaderSource::UamShaderSource(std::string directory, const play::StreamSettings& stream)
    : ShaderSource(std::move(directory))
    , m_stream(stream)
{
    uam_init();
}

UamShaderSource::~UamShaderSource()
{
    uam_deinit();
}

std::optional<deko3d::ShaderSource::Code> UamShaderSource::load(deko3d::StaticShader shader)
{
    return compile(akira::text::format("{}/{}.glsl", directory(), stem(shader)), isVertex(shader), {});
}

std::optional<deko3d::ShaderSource::Code> UamShaderSource::load(const deko3d::VideoFragmentVariant& variant)
{
    return compile(akira::text::format("{}/video_fsh.glsl", directory()), false, fragmentDefines(variant));
}

std::optional<deko3d::ShaderSource::Code> UamShaderSource::compile(const std::string& path, bool vertex,
    const std::string& defines) const
{
    auto source = readFile(path);
    if (!source)
        return std::nullopt;

    const std::string glsl = injectDefines(std::move(*source), defines);
    const char* kind = vertex ? "vertex" : "fragment";
    log::info("UamShaderSource: compiling {} shader {} ({} bytes)", kind, path, glsl.size());

    std::uint8_t* raw = nullptr;
    std::uint32_t size = 0;
    if (!uam_compileDksh(vertex ? uam_pipeline_stage_vertex : uam_pipeline_stage_fragment,
            glsl.c_str(), 3, kMinIssueDelay, &raw, &size))
    {
        log::error("UamShaderSource: failed to compile {} shader {}", kind, path);
        return std::nullopt;
    }
    std::unique_ptr<std::uint8_t, decltype(&std::free)> owned(raw, &std::free);

    log::info("UamShaderSource: {} shader compiled ({} bytes dksh)", kind, size);
    return Code(owned.get(), owned.get() + size);
}

std::string UamShaderSource::injectDefines(std::string source, const std::string& defines)
{
    if (defines.empty())
        return source;

    const std::size_t version = source.find("#version");
    const std::size_t newline = source.find('\n', version == std::string::npos ? 0 : version);
    if (newline == std::string::npos)
        return source + "\n" + defines;

    source.insert(newline + 1, defines);
    return source;
}

std::string UamShaderSource::fragmentDefines(const deko3d::VideoFragmentVariant& variant) const
{
    std::string defines = "#define NO_COLOUR\n";
    if (variant.fsrEasu)
        defines += "#define FSR_EASU\n";
    if (variant.fsrRcas)
        defines += "#define FSR_RCAS\n";
    if (variant.fsrPass)
        defines += "#define FSR_PASS\n";
    if (variant.dithering)
        defines += akira::text::format("#define DITHER_NOISE\n#define DITHER_STRENGTH {:.1f}\n",
            m_stream.ditheringStrength());
    return defines;
}

}
