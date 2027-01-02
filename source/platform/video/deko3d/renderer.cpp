#include "platform/video/deko3d/renderer.hpp"
#include "log/log.hpp"

#include "network/wireguard_manager.hpp"
#include "play/stream_settings.hpp"
#include "play/stream_state.hpp"
#include "util/text_format.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <format>
#include <functional>
#include <ranges>
#include <string>
#include <utility>

extern "C"
{
#include <switch.h>
#include <libavutil/pixfmt.h>
#include <libswscale/swscale.h>
}

namespace akira::platform::deko3d
{

namespace
{
    float ovlSize(float px)
    {
        if (px > 1.0f && px < 200.0f)
            return px;
        return px <= 1.0f ? 8.0f : 24.0f;
    }

    static constexpr unsigned StaticCmdSize = 0x10000;

    struct Vertex
    {
        float position[3];
        float uv[2];
    };

    // Text vertex with color

    constexpr std::array VertexAttribState =
    {
        DkVtxAttribState{ 0, 0, offsetof(Vertex, position), DkVtxAttribSize_3x32, DkVtxAttribType_Float, 0 },
        DkVtxAttribState{ 0, 0, offsetof(Vertex, uv), DkVtxAttribSize_2x32, DkVtxAttribType_Float, 0 },
    };

    constexpr std::array VertexBufferState =
    {
        DkVtxBufferState{ sizeof(Vertex), 0 },
    };

    // Text vertex attributes


    // Full-screen quad vertices (NDC coordinates)
    constexpr std::array QuadVertexData =
    {
        Vertex{ { -1.0f, +1.0f, 0.0f }, { 0.0f, 0.0f } },
        Vertex{ { -1.0f, -1.0f, 0.0f }, { 0.0f, 1.0f } },
        Vertex{ { +1.0f, -1.0f, 0.0f }, { 1.0f, 1.0f } },
        Vertex{ { +1.0f, +1.0f, 0.0f }, { 1.0f, 0.0f } },
    };

    // Helper to convert pixel coords to NDC
    inline void pixelToNDC(float px, float py, int screenW, int screenH, float& ndcX, float& ndcY)
    {
        ndcX = (px / screenW) * 2.0f - 1.0f;
        ndcY = 1.0f - (py / screenH) * 2.0f;
    }
}


auto Deko3dRenderer::upscaling() const -> play::UpscalingSummary
{
    const std::scoped_lock lock(m_upscaling_mutex);
    return m_upscaling;
}

void Deko3dRenderer::publishUpscaling()
{
    play::UpscalingSummary summary;
    if (m_fsr_enabled)
    {
        summary = play::UpscalingSummary{
            .active = true,
            .easu = m_easu_enabled,
            .rcas = m_rcas_enabled,
            .supersampling = m_fsr_supersampling,
            .sharpness = m_fsr_sharpness,
            .inputHeight = m_frame_height,
            .targetHeight = m_easu_enabled ? m_fsr_target_height : m_display_height,
            .displayHeight = m_display_height,
        };
    }
    const std::scoped_lock lock(m_upscaling_mutex);
    m_upscaling = summary;
}

Deko3dRenderer::Deko3dRenderer(GpuHost& gpu, std::unique_ptr<ShaderSource> shaders, std::string decoderLabel,
    play::StreamSettings& stream, const play::StreamState& streamState, const network::WireGuardManager& wireGuard,
    const video::OverlayPalette& palette, DisplayProvider& display,
    const FrameGenerationProvider& generation)
    : m_gpu(gpu)
    , m_palette(palette)
    , m_display(display)
    , m_shaders(std::move(shaders))
    , m_decoder_label(std::move(decoderLabel))
    , m_stream(stream)
    , m_stream_state(streamState)
    , m_wire_guard(wireGuard)
    , m_generation(generation)
    , m_colour(stream.colour())
{
}

Deko3dRenderer::~Deko3dRenderer()
{
    cleanup();

    m_fragment_shader = nullptr;
    m_fsr_easu_shader = nullptr;
    m_fsr_rcas_shader = nullptr;
    m_fsr_pass_shader = nullptr;
    m_fragment_shader_cache.clear();
    m_vertex_shader.reset();
}

bool Deko3dRenderer::initialize(int frame_width, int frame_height)
{
    if (m_initialized)
        return true;

    m_frame_width = frame_width;
    m_frame_height = frame_height;
    m_display_width = m_gpu.displaySize().width;
    m_display_height = m_gpu.displaySize().height;

    log::info("Deko3dRenderer::initialize: frame={}x{}", frame_width, frame_height);

    m_device = m_gpu.device();
    m_queue = m_gpu.queue();

    auto staticCmdmem = reserve(GpuBuffer::Kind::data, StaticCmdSize, DK_CMDMEM_ALIGNMENT);
    auto updateCmdmem
        = reserve(GpuBuffer::Kind::data, UpdateCmdSize, DK_CMDMEM_ALIGNMENT);
    auto colourUniform = reserve(GpuBuffer::Kind::data, DK_UNIFORM_BUF_ALIGNMENT, DK_UNIFORM_BUF_ALIGNMENT);
    auto vertexBuffer = reserve(GpuBuffer::Kind::data, sizeof(QuadVertexData), alignof(Vertex));
    if (!staticCmdmem || !updateCmdmem || !colourUniform || !vertexBuffer)
        return false;
    m_static_cmdmem = std::move(*staticCmdmem);
    m_update_cmdmem = std::move(*updateCmdmem);
    m_colour_uniform = std::move(*colourUniform);
    m_vertex_buffer = std::move(*vertexBuffer);

    m_cmdbuf = dk::CmdBufMaker{m_device}.create();
    m_cmdbuf.addMemory(m_static_cmdmem.memblock(), m_static_cmdmem.offset(), m_static_cmdmem.size());

    m_update_cmdbuf = dk::CmdBufMaker{m_device}.create();

    if (ditherUniformNeeded())
    {
        auto ditherUniform = reserve(GpuBuffer::Kind::data, DK_UNIFORM_BUF_ALIGNMENT, DK_UNIFORM_BUF_ALIGNMENT);
        if (!ditherUniform)
            return false;
        m_dither_uniform = std::move(*ditherUniform);
        writeDitherUniform();
    }

    m_colour_dirty.store(true, std::memory_order_release);
    writeColourUniform();

    bool dithering = m_stream.ditheringEnabled();
    m_dithering_wanted.store(dithering, std::memory_order_relaxed);
    if (!compileVideoShaders(dithering))
    {
        log::error("Failed to compile video shaders");
        return false;
    }

    std::ranges::copy(std::as_bytes(std::span{QuadVertexData}), m_vertex_buffer.cpuBytes().begin());


    log::info("Deko3dRenderer: shaders and vertex buffer initialized");

    m_initialized = true;
    m_presentation = m_gpu.present(*this, m_display, playout());
    return true;
}

bool Deko3dRenderer::setupTextures(const VideoFrame& frame)
{
    if (m_textures)
        return true;

    m_textures = FrameTextures::create(m_gpu, frame);
    if (!m_textures)
        return false;

    m_frame_width = frame.width;
    m_frame_height = frame.height;

    bool easuSetting = m_stream_state.easuEnabled();
    bool rcasSetting = m_stream.rcasEnabled();
    int targetH = m_stream_state.easuTargetHeight();
    int targetW = (targetH * 16) / 9;
    bool easuNeeded = easuSetting && targetH > 0 && (m_frame_width < targetW || m_frame_height < targetH);
    m_fsr_pending = easuNeeded || rcasSetting;

    recordStaticVideoCommands();
    setupGenerator(frame);

    return true;
}

void Deko3dRenderer::setupGenerator(const VideoFrame& frame)
{
    if (!m_stream.frameGeneration())
        return;
    m_generation_timing = {};
    auto made = m_generation.create(m_gpu, *m_shaders,
        { .width = static_cast<std::uint32_t>(frame.width), .height = static_cast<std::uint32_t>(frame.height) });
    if (made)
        m_generator = std::move(*made);
    else
        log::warning("[FRAMEGEN] {} is off for this stream: {}", m_generation.name(),
            made.error() == FrameGenerationProvider::Failure::shader ? "a shader is missing" : "not enough GPU memory");
}

void Deko3dRenderer::logGenerationTiming()
{
    if (!m_generator)
        return;
    const std::optional<play::GenerationTiming::Steps> cost = m_generator->takeCost();
    if (!cost)
        return;
    m_generation_time.add(std::ranges::fold_left(*cost, std::chrono::nanoseconds{}, std::plus{}));
    const std::optional<play::GenerationTiming::Summary> summary = m_generation_timing.measured(*cost);
    if (!summary)
        return;
    using Milliseconds = std::chrono::duration<double, std::milli>;
    std::string steps;
    for (const auto& [step, spent] : std::views::zip(m_generator->stepNames(), summary->steps))
        steps += akira::text::format(" {} {:.2f}", step, Milliseconds(spent).count());
    log::info("[FRAMEGEN] gpu avg {:.2f} max {:.2f} ms ({} ); {} generated, {} ahead of time, {} skipped while busy",
        Milliseconds(summary->average).count(), Milliseconds(summary->longest).count(), steps,
        std::exchange(m_generated, 0), std::exchange(m_generated_ahead, 0), std::exchange(m_generator_busy, 0));
}

void Deko3dRenderer::advance(const play::Advance& advance)
{
    m_frames.advance(advance.discarded);
}

auto Deko3dRenderer::newestFrame() -> std::optional<VideoFrame>
{
    const std::scoped_lock lock(m_frame_ring_mutex);
    return m_frame_ring[(m_frame_ring_index - 1 + FRAME_RING_SIZE) % FRAME_RING_SIZE];
}

void Deko3dRenderer::remember(const VideoFrame& frame)
{
    const std::scoped_lock lock(m_frame_ring_mutex);
    m_frame_ring[m_frame_ring_index] = frame;
    m_frame_ring_index = (m_frame_ring_index + 1) % FRAME_RING_SIZE;
}

void Deko3dRenderer::showArrived(const VideoFrame& arrived, FrameRecorder& recorder)
{
    const std::optional<VideoFrame> previous = newestFrame();
    if (m_generator && previous && previous->generation != arrived.generation)
        m_generator->waitIdle();
    remember(arrived);
    logGenerationTiming();
    m_playing.reset();
    if (m_step && previous)
        playBetween(*previous, arrived, m_step->count);
    if (showBetween(recorder))
        return;
    m_textures->show(arrived, recorder);
    m_screen_delay.shown(play::ScreenDelay::Clock::now());
}

auto Deko3dRenderer::Prepared::joins(const VideoFrame& first, const VideoFrame& second) const -> bool
{
    const auto same = [](const VideoFrame& left, const VideoFrame& right) {
        return left.storage == right.storage && left.cacheKey == right.cacheKey && left.generation == right.generation;
    };
    return same(earlier, first) && same(later, second);
}

auto Deko3dRenderer::generate(const VideoFrame& earlier, const VideoFrame& later, std::uint32_t betweens)
    -> std::optional<Prepared>
{
    if (!m_generator || !m_textures || earlier.generation != later.generation || !m_textures->fits(earlier)
        || !m_textures->fits(later))
        return std::nullopt;
    const Planes from = m_textures->planesOf(earlier);
    const Planes to = m_textures->planesOf(later);
    std::vector<FrameGenerator::Between> made = m_generator->between(from, to, betweens);
    if (made.empty())
        return std::nullopt;
    return Prepared{ .earlier = earlier, .later = later, .betweens = std::move(made) };
}

void Deko3dRenderer::prepareNext(std::uint32_t betweens)
{
    const std::optional<VideoFrame> previous = newestFrame();
    const std::optional<VideoFrame> next = m_frames.upcoming();
    if (!previous || !next || (m_prepared && m_prepared->joins(*previous, *next)))
        return;
    if (std::optional<Prepared> made = generate(*previous, *next, betweens))
        m_prepared = std::move(made);
}

void Deko3dRenderer::playBetween(const VideoFrame& earlier, const VideoFrame& later, std::uint32_t betweens)
{
    std::optional<Prepared> prepared = std::exchange(m_prepared, std::nullopt);
    const bool ahead = prepared && prepared->joins(earlier, later);
    m_playing = ahead ? std::move(prepared) : generate(earlier, later, betweens);
    m_generated_ahead += ahead ? 1 : 0;
    if (m_generator && !m_playing)
        ++m_generator_busy;
}

auto Deko3dRenderer::showBetween(FrameRecorder& recorder) -> bool
{
    if (!m_step || !m_playing || m_step->index >= m_playing->betweens.size())
        return false;
    const FrameGenerator::Between& between = m_playing->betweens[m_step->index];
    ++m_generated;
    ++m_generated_frame_count;
    recorder.waitFor(between.ready);
    m_textures->show(between.planes, recorder);
    return true;
}

auto Deko3dRenderer::repeats(const VideoFrame& frame) -> bool
{
    constexpr std::size_t columns = 32;
    constexpr std::size_t rows = 18;
    if (!m_generator || !frame.storage || frame.width <= 0 || frame.height <= 0 || frame.layout != PlaneLayout::PitchLinear)
        return false;
    const auto* luma = static_cast<const std::uint8_t*>(frame.storage);
    std::array<const std::uint8_t*, columns * rows> points{};
    for (std::size_t index = 0; index < points.size(); ++index)
    {
        const std::size_t x = (2 * (index % columns) + 1) * static_cast<std::size_t>(frame.width) / (2 * columns);
        const std::size_t y = (2 * (index / columns) + 1) * static_cast<std::size_t>(frame.height) / (2 * rows);
        points[index] = luma + y * frame.lumaPitch + x;
        armDCacheFlush(const_cast<std::uint8_t*>(points[index]), 1);
    }
    std::array<std::uint8_t, columns * rows> samples{};
    std::ranges::transform(points, samples.begin(), [](const std::uint8_t* point) { return *point; });
    const bool wasHalved = m_repeats.halved();
    const bool repeated = m_repeats.sees(samples) == play::RepeatDetector::Picture::repeated;
    const bool halved = m_repeats.halved();
    const std::uint32_t rate = halved ? 30 : 60;
    if (halved != wasHalved)
        log::info("[FRAMEGEN] the game now draws {} pictures a second in this 60 fps stream", rate);
    m_game_fps.store(static_cast<int>(rate), std::memory_order_relaxed);
    return halved && repeated;
}

void Deko3dRenderer::releaseTextures()
{
    m_gpu.waitIdle();

    m_prepared.reset();
    m_playing.reset();
    m_generator.reset();
    m_textures.reset();

    cleanupFsr();
    m_fsr_pending = false;

    m_video_cmdlist = 0;
}

void Deko3dRenderer::recordStaticVideoCommands()
{
    m_cmdbuf.clear();

    m_cmdbuf.bindRasterizerState(dk::RasterizerState{}.setCullMode(DkFace_None));
    m_cmdbuf.bindDepthStencilState(dk::DepthStencilState{}
        .setDepthTestEnable(false)
        .setDepthWriteEnable(false)
        .setStencilTestEnable(false));
    m_cmdbuf.bindColorState(dk::ColorState{});
    m_cmdbuf.bindColorWriteState(dk::ColorWriteState{});

    m_cmdbuf.bindShaders(DkStageFlag_GraphicsMask, { m_vertex_shader->get(), m_fragment_shader->get() });
    m_textures->sampleFrom(m_cmdbuf);
    bindDitherUniform(m_cmdbuf);
    bindColourUniform(m_cmdbuf);

    m_cmdbuf.bindVtxBuffer(0, m_vertex_buffer.gpuAddress(), m_vertex_buffer.size());
    m_cmdbuf.bindVtxAttribState(VertexAttribState);
    m_cmdbuf.bindVtxBufferState(VertexBufferState);

    m_cmdbuf.draw(DkPrimitive_Quads, QuadVertexData.size(), 1, 0, 0);

    m_video_cmdlist = m_cmdbuf.finishList();
    log::info("Deko3dRenderer: static video command list recorded");
}

auto Deko3dRenderer::reserve(GpuBuffer::Kind kind, std::uint32_t size, std::uint32_t alignment)
    -> std::optional<GpuBuffer>
{
    auto buffer = m_gpu.allocate(kind, size, alignment);
    if (!buffer)
        log::error("Deko3dRenderer: could not allocate {} bytes of GPU memory", size);
    return buffer;
}

auto Deko3dRenderer::loadShader(std::optional<ShaderSource::Code> code) -> std::optional<Shader>
{
    if (!code)
        return std::nullopt;

    auto shader = Shader::load(m_gpu, *code);
    if (!shader)
        log::error("Deko3dRenderer: failed to load shader into GPU memory");
    return shader;
}

bool Deko3dRenderer::ensureVertexShaderCompiled()
{
    if (!m_vertex_shader)
        m_vertex_shader = loadShader(m_shaders->load(StaticShader::VideoVertex));
    return m_vertex_shader.has_value();
}

const Shader* Deko3dRenderer::getOrCreateFragmentShader(const VideoFragmentVariant& key)
{
    if (const auto cached = std::ranges::find_if(m_fragment_shader_cache,
            [&key](const auto& variant) { return variant->key == key; });
        cached != m_fragment_shader_cache.end())
        return &(*cached)->shader;

    auto shader = loadShader(m_shaders->load(key));
    if (!shader)
        return nullptr;

    auto variant = std::make_unique<CachedFragmentShader>(CachedFragmentShader{ .key = key, .shader = std::move(*shader) });
    return &m_fragment_shader_cache.emplace_back(std::move(variant))->shader;
}

bool Deko3dRenderer::ditherUniformNeeded() const
{
    return m_shaders->ditherStrength() == DitherStrength::Uniform;
}

void Deko3dRenderer::writeDitherUniform()
{
    if (!m_dither_uniform.valid())
        return;

    const std::array<float, 4> constants{ m_stream.ditheringStrength(), 0.0f, 0.0f, 0.0f };
    memcpy(m_dither_uniform.cpuBytes().data(), constants.data(), sizeof(constants));
}

void Deko3dRenderer::bindDitherUniform(dk::CmdBuf cmdbuf)
{
    if (m_dither_uniform.valid())
        cmdbuf.bindUniformBuffer(DkStage_Fragment, DitherUniformBinding,
            m_dither_uniform.gpuAddress(), m_dither_uniform.size());
}

void Deko3dRenderer::setColour(const play::ColourAdjustments& colour)
{
    const std::scoped_lock lock(m_colour_mutex);
    m_colour = colour;
    m_colour_dirty.store(true, std::memory_order_release);
}

void Deko3dRenderer::writeColourUniform()
{
    if (!m_colour_uniform.valid() || !m_colour_dirty.exchange(false, std::memory_order_acq_rel))
        return;
    std::array<float, 4> constants{};
    {
        const std::scoped_lock lock(m_colour_mutex);
        constants = m_colour.shaderConstants();
    }
    memcpy(m_colour_uniform.cpuBytes().data(), constants.data(), sizeof(constants));
}

void Deko3dRenderer::bindColourUniform(dk::CmdBuf cmdbuf)
{
    if (m_colour_uniform.valid())
        cmdbuf.bindUniformBuffer(DkStage_Fragment, ColourUniformBinding, m_colour_uniform.gpuAddress(),
            m_colour_uniform.size());
}

bool Deko3dRenderer::compileVideoShaders(bool dithering)
{
    log::info("Deko3dRenderer: compiling video shaders (dithering={})", dithering);

    if (!ensureVertexShaderCompiled())
        return false;

    m_fragment_shader = getOrCreateFragmentShader(VideoFragmentVariant{
        .dithering = dithering,
    });
    if (!m_fragment_shader)
        return false;

    m_dithering_enabled = dithering;
    writeDitherUniform();
    log::info("Deko3dRenderer: video shaders compiled successfully");
    return true;
}

void Deko3dRenderer::setDithering(bool enabled)
{
    m_dithering_wanted.store(enabled, std::memory_order_relaxed);
}

void Deko3dRenderer::initFsr()
{
    m_gpu.waitIdle();

    m_easu_enabled = false;
    m_rcas_enabled = m_stream.rcasEnabled();
    m_fsr_sharpness = m_stream.rcasSharpness();

    int targetH = m_stream_state.easuTargetHeight();
    int targetW = (targetH * 16) / 9;
    if (m_stream_state.easuEnabled() && targetH > 0 &&
        (m_frame_width < targetW || m_frame_height < targetH))
    {
        m_easu_enabled = true;
        m_fsr_target_height = targetH;
        m_fsr_target_width = targetW;
    }
    else
    {
        m_fsr_target_height = m_display_height;
        m_fsr_target_width = m_display_width;
    }

    if (!m_easu_enabled && !m_rcas_enabled)
        return;

    m_fsr_supersampling = (m_fsr_target_width > m_display_width || m_fsr_target_height > m_display_height);

    log::info("Deko3dRenderer::initFsr: input={}x{} target={}x{} display={}x{} ss={} ratio={:.2f}x{:.2f}",
        m_frame_width, m_frame_height, m_fsr_target_width, m_fsr_target_height,
        m_display_width, m_display_height, m_fsr_supersampling,
        (float)m_fsr_target_width / m_frame_width, (float)m_fsr_target_height / m_frame_height);

    if (!ensureVertexShaderCompiled())
        return;

    bool dithering = m_stream.ditheringEnabled();

    if (m_easu_enabled)
    {
        m_fsr_easu_shader = getOrCreateFragmentShader(VideoFragmentVariant{
            .dithering = dithering,
            .fsrEasu = true,
        });
        if (!m_fsr_easu_shader)
            return;
    }
    if (m_rcas_enabled)
    {
        m_fsr_rcas_shader = getOrCreateFragmentShader(VideoFragmentVariant{
            .fsrRcas = true,
        });
        if (!m_fsr_rcas_shader)
            return;
    }
    m_fsr_pass_shader = getOrCreateFragmentShader(VideoFragmentVariant{
        .fsrPass = true,
    });
    if (!m_fsr_pass_shader)
        return;

    dk::ImageLayoutMaker{m_device}
        .setType(DkImageType_2D)
        .setFormat(DkImageFormat_RGBA8_Unorm)
        .setDimensions(m_fsr_target_width, m_fsr_target_height, 1)
        .setFlags(DkImageFlags_UsageRender | DkImageFlags_UsageLoadStore | DkImageFlags_Usage2DEngine)
        .initialize(m_rt_easu_layout);

    auto easuTarget = reserve(GpuBuffer::Kind::image, static_cast<std::uint32_t>(m_rt_easu_layout.getSize()),
        m_rt_easu_layout.getAlignment());
    auto uniforms = reserve(GpuBuffer::Kind::data, 512, DK_UNIFORM_BUF_ALIGNMENT);
    auto staticCmdmem = reserve(GpuBuffer::Kind::data, FsrStaticCmdSize, DK_CMDMEM_ALIGNMENT);
    auto rcasCmdmem = reserve(GpuBuffer::Kind::data, FsrRcasCmdSize * m_gpu.framesInFlight(), DK_CMDMEM_ALIGNMENT);
    const bool separateRcasTarget = m_fsr_supersampling && m_rcas_enabled;
    std::optional<GpuBuffer> rcasTarget;
    if (separateRcasTarget)
        rcasTarget = reserve(GpuBuffer::Kind::image, static_cast<std::uint32_t>(m_rt_easu_layout.getSize()),
            m_rt_easu_layout.getAlignment());
    if (!easuTarget || !uniforms || !staticCmdmem || !rcasCmdmem || (separateRcasTarget && !rcasTarget))
        return;
    std::optional<int> easuSlot = m_gpu.allocateImageSlot();
    std::optional<int> rcasSlot = separateRcasTarget ? m_gpu.allocateImageSlot() : std::nullopt;
    if (!easuSlot || (separateRcasTarget && !rcasSlot))
    {
        if (easuSlot)
            m_gpu.freeImageSlot(*easuSlot);
        if (rcasSlot)
            m_gpu.freeImageSlot(*rcasSlot);
        return;
    }
    m_rt_easu_handle = std::move(*easuTarget);
    m_fsr_uniform_buffer = std::move(*uniforms);
    m_fsr_static_cmdmem = std::move(*staticCmdmem);
    m_fsr_rcas_cmdmem = std::move(*rcasCmdmem);

    m_rt_easu_image.initialize(m_rt_easu_layout, m_rt_easu_handle.memblock(), m_rt_easu_handle.offset());
    m_rt_easu_desc.initialize(m_rt_easu_image, true);
    m_rt_easu_texture_id = easuSlot;

    if (separateRcasTarget)
    {
        m_rt_rcas_handle = std::move(*rcasTarget);
        m_rt_rcas_image.initialize(m_rt_easu_layout, m_rt_rcas_handle.memblock(), m_rt_rcas_handle.offset());
        m_rt_rcas_desc.initialize(m_rt_rcas_image, true);
        m_rt_rcas_texture_id = rcasSlot;
    }

    computeFsrConstants();

    m_fsr_static_cmdbuf = dk::CmdBufMaker{m_device}.create();
    m_fsr_static_cmdbuf.addMemory(m_fsr_static_cmdmem.memblock(), m_fsr_static_cmdmem.offset(), m_fsr_static_cmdmem.size());

    m_fsr_rcas_cmdbuf = dk::CmdBufMaker{m_device}.create();

    m_update_cmdbuf.clear();
    m_update_cmdbuf.addMemory(
        m_update_cmdmem.memblock(),
        m_update_cmdmem.offset(),
        UpdateCmdSize);
    if (!m_gpu.writeImageSlot(m_update_cmdbuf, *m_rt_easu_texture_id, m_rt_easu_desc))
        log::error("Deko3dRenderer::initFsr: failed to bind EASU descriptor (id={})", *m_rt_easu_texture_id);
    if (m_rt_rcas_texture_id)
    {
        if (!m_gpu.writeImageSlot(m_update_cmdbuf, *m_rt_rcas_texture_id, m_rt_rcas_desc))
            log::error("Deko3dRenderer::initFsr: failed to bind RCAS descriptor (id={})", *m_rt_rcas_texture_id);
    }
    m_gpu.invalidateImageSlots(m_update_cmdbuf);
    m_queue.submitCommands(m_update_cmdbuf.finishList());
    m_gpu.waitIdle();

    recordFsrCommands();

    m_fsr_enabled = true;
    publishUpscaling();
    log::info("Deko3dRenderer::initFsr: initialized, sharpness={}", m_fsr_sharpness);
}

void Deko3dRenderer::computeFsrConstants()
{
    struct {
        uint32_t con0[4];
        uint32_t con1[4];
        uint32_t con2[4];
        uint32_t con3[4];
        uint32_t rcas_con0[4];
    } constants;

    float inputW = static_cast<float>(m_frame_width);
    float inputH = static_cast<float>(m_frame_height);
    float outputW = static_cast<float>(m_fsr_target_width);
    float outputH = static_cast<float>(m_fsr_target_height);

    auto f2u = [](float f) -> uint32_t {
        uint32_t u;
        memcpy(&u, &f, sizeof(u));
        return u;
    };

    constants.con0[0] = f2u(inputW / outputW);
    constants.con0[1] = f2u(inputH / outputH);
    constants.con0[2] = f2u(0.5f * inputW / outputW - 0.5f);
    constants.con0[3] = f2u(0.5f * inputH / outputH - 0.5f);

    constants.con1[0] = f2u(1.0f / inputW);
    constants.con1[1] = f2u(1.0f / inputH);
    constants.con1[2] = f2u(1.0f / inputW);
    constants.con1[3] = f2u(-1.0f / inputH);

    constants.con2[0] = f2u(-1.0f / inputW);
    constants.con2[1] = f2u(2.0f / inputH);
    constants.con2[2] = f2u(1.0f / inputW);
    constants.con2[3] = f2u(2.0f / inputH);

    constants.con3[0] = f2u(0.0f / inputW);
    constants.con3[1] = f2u(4.0f / inputH);
    constants.con3[2] = 0;
    constants.con3[3] = 0;

    memcpy(m_fsr_uniform_buffer.cpuBytes().data(), &constants, sizeof(constants));

    struct { uint32_t con0[4]; } rcas_constants;
    float sharpnessLinear = exp2f(-m_fsr_sharpness);
    rcas_constants.con0[0] = f2u(sharpnessLinear);
    rcas_constants.con0[1] = 0;
    rcas_constants.con0[2] = 0;
    rcas_constants.con0[3] = 0;

    memcpy(m_fsr_uniform_buffer.cpuBytes().subspan(256).data(), &rcas_constants, sizeof(rcas_constants));
}

void Deko3dRenderer::recordFsrCommands()
{
    m_fsr_static_cmdbuf.clear();
    m_fsr_static_cmdbuf.addMemory(m_fsr_static_cmdmem.memblock(), m_fsr_static_cmdmem.offset(), m_fsr_static_cmdmem.size());

    dk::ImageView easuTarget{m_rt_easu_image};
    m_fsr_static_cmdbuf.bindRenderTargets(&easuTarget);
    m_fsr_static_cmdbuf.setViewports(0, {{ 0.0f, 0.0f, (float)m_fsr_target_width, (float)m_fsr_target_height, 0.0f, 1.0f }});
    m_fsr_static_cmdbuf.setScissors(0, {{ 0, 0, (uint32_t)m_fsr_target_width, (uint32_t)m_fsr_target_height }});

    m_fsr_static_cmdbuf.bindRasterizerState(dk::RasterizerState{}.setCullMode(DkFace_None));
    m_fsr_static_cmdbuf.bindDepthStencilState(dk::DepthStencilState{}
        .setDepthTestEnable(false)
        .setDepthWriteEnable(false)
        .setStencilTestEnable(false));
    m_fsr_static_cmdbuf.bindColorState(dk::ColorState{});
    m_fsr_static_cmdbuf.bindColorWriteState(dk::ColorWriteState{});

    if (m_easu_enabled)
    {
        m_fsr_static_cmdbuf.bindShaders(DkStageFlag_GraphicsMask, { m_vertex_shader->get(), m_fsr_easu_shader->get() });
        m_textures->sampleFrom(m_fsr_static_cmdbuf);
        m_fsr_static_cmdbuf.bindUniformBuffer(DkStage_Fragment, 0,
            m_fsr_uniform_buffer.gpuAddress(), 64);
        bindDitherUniform(m_fsr_static_cmdbuf);
        bindColourUniform(m_fsr_static_cmdbuf);
    }
    else
    {
        m_fsr_static_cmdbuf.bindShaders(DkStageFlag_GraphicsMask, { m_vertex_shader->get(), m_fragment_shader->get() });
        m_textures->sampleFrom(m_fsr_static_cmdbuf);
        bindDitherUniform(m_fsr_static_cmdbuf);
        bindColourUniform(m_fsr_static_cmdbuf);
    }
    m_fsr_static_cmdbuf.bindVtxBuffer(0, m_vertex_buffer.gpuAddress(), m_vertex_buffer.size());
    m_fsr_static_cmdbuf.bindVtxAttribState(VertexAttribState);
    m_fsr_static_cmdbuf.bindVtxBufferState(VertexBufferState);
    m_fsr_static_cmdbuf.draw(DkPrimitive_Quads, QuadVertexData.size(), 1, 0, 0);

    m_fsr_easu_cmdlist = m_fsr_static_cmdbuf.finishList();

    log::info("Deko3dRenderer: FSR EASU command list recorded");
}

void Deko3dRenderer::cleanupFsr()
{
    if (!m_fsr_enabled)
        return;

    log::info("Deko3dRenderer::cleanupFsr");

    m_fsr_easu_cmdlist = 0;

    m_fsr_static_cmdmem = {};
    m_fsr_rcas_cmdmem = {};
    m_fsr_uniform_buffer = {};

    if (m_rt_easu_texture_id) {
        m_gpu.freeImageSlot(*m_rt_easu_texture_id);
        m_rt_easu_texture_id.reset();
    }
    if (m_rt_rcas_texture_id) {
        m_gpu.freeImageSlot(*m_rt_rcas_texture_id);
        m_rt_rcas_texture_id.reset();
    }

    m_rt_easu_handle = {};
    m_rt_rcas_handle = {};
    m_rt_easu_image = dk::Image{};

    m_fsr_easu_shader = nullptr;
    m_fsr_rcas_shader = nullptr;
    m_fsr_pass_shader = nullptr;
    m_easu_enabled = false;
    m_rcas_enabled = false;

    m_fsr_enabled = false;
    publishUpscaling();
}

void Deko3dRenderer::setPaused(bool paused)
{
    m_paused.store(paused, std::memory_order_relaxed);
    if (m_presentation)
        m_presentation->paused(paused);
}

void Deko3dRenderer::draw(const VideoFrame& frame)
{
    if (!m_initialized)
        return;

    if (!frame.storage || frame.width <= 0 || frame.height <= 0)
        return;

    if (m_paused.load(std::memory_order_relaxed))
        return;

    m_frames.push(frame);
    m_frame_bound.store(true, std::memory_order_release);
}

void Deko3dRenderer::presentFrame(const VideoFrame& frame)
{
    const std::uint32_t streamRate = m_stream_rate.arrived(play::StreamRate::Clock::now(), playout().sourceRate);
    const bool repeated = streamRate == 60 && repeats(frame);
    if (m_presentation)
        m_presentation->sourceRate(streamRate == 60 && m_repeats.halved() ? 30 : streamRate);
    if (repeated)
        return;

    draw(frame);

    if (!m_frame_bound.load(std::memory_order_acquire) || m_paused.load(std::memory_order_relaxed))
        return;

    m_presentation->frameReady();
}

auto Deko3dRenderer::playout() const -> play::Playout
{
    return play::Playout{
        .sourceRate = static_cast<std::uint32_t>(play::toInt(m_stream.videoFps(m_stream_state.profile()))),
        .paced = m_stream.framePacing() || m_stream.frameGeneration(),
        .mostBetweens = !m_stream.frameGeneration() ? 0U : m_stream.fullRateGeneration() ? 3U : 1U,
    };
}

void Deko3dRenderer::record(FrameRecorder& frame)
{
    renderVideo(frame);
}

void Deko3dRenderer::recordPresentedFrame()
{
    auto now = std::chrono::steady_clock::now();
    if (!m_render_fps_init)
    {
        m_render_fps_start = now;
        m_render_frame_count = 0;
        m_render_fps_init = true;
    }

    m_render_frame_count++;
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_render_fps_start).count();
    if (elapsed >= 1000)
    {
        m_render_fps.store((m_render_frame_count * 1000.0f) / elapsed, std::memory_order_relaxed);
        m_generated_fps.store((std::exchange(m_generated_frame_count, 0) * 1000.0f) / elapsed, std::memory_order_relaxed);
        log::info("Deko3dRenderer: {} frames presented, 0 copied on the CPU, {} decoder surfaces mapped, {} rebinds in {} ms; "
                  "real frames shown {:.1f} ms after decoding; drawing takes {:.2f} ms",
            m_render_frame_count, m_textures->surfaces(), m_textures->takeRebinds(), elapsed, m_screen_delay.milliseconds(), getDrawMs());
        m_render_frame_count = 0;
        m_render_fps_start = now;
    }
}

void Deko3dRenderer::renderVideo(FrameRecorder& frame)
{
    if (!m_initialized || !m_frame_bound.load(std::memory_order_acquire))
        return;

    const std::optional<play::FrameQueue<VideoFrame>::Arrival> arriving = m_frames.take();

    if (arriving)
    {
        if (m_textures && !m_textures->fits(arriving->frame))
        {
            log::info("Deko3dRenderer: frame format changed from {}x{} to {}x{}, rebuilding textures",
                m_frame_width, m_frame_height, arriving->frame.width, arriving->frame.height);
            releaseTextures();
        }
        if (!m_textures && !setupTextures(arriving->frame))
            return;
    }

    if (!m_textures)
        return;

    if (const bool dithering = m_dithering_wanted.load(std::memory_order_relaxed); dithering != m_dithering_enabled)
    {
        log::info("Deko3dRenderer: switching dithering to {}", dithering);
        if (compileVideoShaders(dithering))
            recordStaticVideoCommands();
    }

    writeColourUniform();

    if (m_fsr_pending)
    {
        m_gpu.waitIdle();
        initFsr();
        m_fsr_pending = false;
    }

    if (!m_fsr_enabled && !m_video_cmdlist)
        return;

    if (arriving)
    {
        m_screen_delay.taken(arriving->at);
        showArrived(arriving->frame, frame);
    }
    else if (!showBetween(frame))
    {
        if (const std::optional<VideoFrame> newest = newestFrame())
        {
            m_textures->show(*newest, frame);
            m_screen_delay.shown(play::ScreenDelay::Clock::now());
        }
    }

    if (!m_textures->showing())
        return;

    if (m_fsr_enabled)
    {
        frame.run(m_fsr_easu_cmdlist);
        frame.settle();

        dk::Image& framebuffer = frame.target();
        m_fsr_rcas_cmdbuf.clear();
        m_fsr_rcas_cmdbuf.addMemory(m_fsr_rcas_cmdmem.memblock(),
            m_fsr_rcas_cmdmem.offset() + m_fsr_rcas_cmdmem_slice * FsrRcasCmdSize, FsrRcasCmdSize);
        m_fsr_rcas_cmdmem_slice = (m_fsr_rcas_cmdmem_slice + 1) % m_gpu.framesInFlight();

        dk::ImageView colorTarget{framebuffer};
        m_fsr_rcas_cmdbuf.bindRenderTargets(&colorTarget);
        m_fsr_rcas_cmdbuf.setViewports(0, {{ 0.0f, 0.0f, (float)m_display_width, (float)m_display_height, 0.0f, 1.0f }});
        m_fsr_rcas_cmdbuf.setScissors(0, {{ 0, 0, (uint32_t)m_display_width, (uint32_t)m_display_height }});

        m_fsr_rcas_cmdbuf.bindRasterizerState(dk::RasterizerState{}.setCullMode(DkFace_None));
        m_fsr_rcas_cmdbuf.bindDepthStencilState(dk::DepthStencilState{}
            .setDepthTestEnable(false)
            .setDepthWriteEnable(false)
            .setStencilTestEnable(false));
        m_fsr_rcas_cmdbuf.bindColorState(dk::ColorState{});
        m_fsr_rcas_cmdbuf.bindColorWriteState(dk::ColorWriteState{});

        if (m_rcas_enabled)
        {
            m_fsr_rcas_cmdbuf.bindShaders(DkStageFlag_GraphicsMask, { m_vertex_shader->get(), m_fsr_rcas_shader->get() });
            m_fsr_rcas_cmdbuf.bindTextures(DkStage_Fragment, 0, dkMakeTextureHandle(*m_rt_easu_texture_id, 0));
            m_fsr_rcas_cmdbuf.bindUniformBuffer(DkStage_Fragment, 0,
                m_fsr_uniform_buffer.gpuAddress() + 256, 16);
        }
        else
        {
            m_fsr_rcas_cmdbuf.bindShaders(DkStageFlag_GraphicsMask, { m_vertex_shader->get(), m_fsr_pass_shader->get() });
            m_fsr_rcas_cmdbuf.bindTextures(DkStage_Fragment, 0, dkMakeTextureHandle(*m_rt_easu_texture_id, 0));
        }
        m_fsr_rcas_cmdbuf.bindVtxBuffer(0, m_vertex_buffer.gpuAddress(), m_vertex_buffer.size());
        m_fsr_rcas_cmdbuf.bindVtxAttribState(VertexAttribState);
        m_fsr_rcas_cmdbuf.bindVtxBufferState(VertexBufferState);

        if (m_fsr_supersampling && m_rcas_enabled)
        {
            dk::ImageView rcasTarget{m_rt_rcas_image};
            m_fsr_rcas_cmdbuf.bindRenderTargets(&rcasTarget);
            m_fsr_rcas_cmdbuf.setViewports(0, {{ 0.0f, 0.0f, (float)m_fsr_target_width, (float)m_fsr_target_height, 0.0f, 1.0f }});
            m_fsr_rcas_cmdbuf.setScissors(0, {{ 0, 0, (uint32_t)m_fsr_target_width, (uint32_t)m_fsr_target_height }});
            m_fsr_rcas_cmdbuf.draw(DkPrimitive_Quads, QuadVertexData.size(), 1, 0, 0);

            dk::ImageView finalTarget{framebuffer};
            m_fsr_rcas_cmdbuf.bindRenderTargets(&finalTarget);
            m_fsr_rcas_cmdbuf.setViewports(0, {{ 0.0f, 0.0f, (float)m_display_width, (float)m_display_height, 0.0f, 1.0f }});
            m_fsr_rcas_cmdbuf.setScissors(0, {{ 0, 0, (uint32_t)m_display_width, (uint32_t)m_display_height }});
            m_fsr_rcas_cmdbuf.bindShaders(DkStageFlag_GraphicsMask, { m_vertex_shader->get(), m_fsr_pass_shader->get() });
            m_fsr_rcas_cmdbuf.bindTextures(DkStage_Fragment, 0, dkMakeTextureHandle(*m_rt_rcas_texture_id, 0));
            m_fsr_rcas_cmdbuf.draw(DkPrimitive_Quads, QuadVertexData.size(), 1, 0, 0);
        }
        else
        {
            m_fsr_rcas_cmdbuf.draw(DkPrimitive_Quads, QuadVertexData.size(), 1, 0, 0);
        }

        frame.run(m_fsr_rcas_cmdbuf.finishList());
    }
    else
    {
        frame.run(m_video_cmdlist);
    }
    frame.flush();


    recordPresentedFrame();
}

void Deko3dRenderer::cleanup()
{

    if (!m_initialized)
        return;

    log::info("Deko3dRenderer::cleanup");

    m_presentation.reset();
    m_prepared.reset();
    m_playing.reset();
    m_generator.reset();

    m_gpu.waitIdle();

    m_textures.reset();

    m_frames.clear();

    {
        std::lock_guard lock(m_frame_ring_mutex);
        m_frame_ring.fill(std::nullopt);
        m_frame_ring_index = 0;
    }

    cleanupFsr();

    m_vertex_buffer = {};
    m_dither_uniform = {};
    m_colour_uniform = {};

    m_video_cmdlist = 0;
    m_update_cmdmem = {};
    m_static_cmdmem = {};

    m_frame_bound.store(false, std::memory_order_release);

    m_initialized = false;
}

void Deko3dRenderer::waitIdle()
{
    if (m_initialized)
    {
        m_gpu.waitIdle();
    }
}


bool Deko3dRenderer::captureLastFrame(std::vector<uint8_t>& rgba, int& width, int& height)
{
    if (!m_initialized)
        return false;

    std::optional<VideoFrame> held;
    {
        std::lock_guard lock(m_frame_ring_mutex);
        const int newest = (m_frame_ring_index - 1 + FRAME_RING_SIZE) % FRAME_RING_SIZE;
        held = m_frame_ring[newest];
    }
    if (!held || !held->storage || held->width <= 0 || held->height <= 0)
        return false;

    const VideoFrame& src = *held;
    if (src.prepareCpuRead)
        src.prepareCpuRead();

    const int srcW = src.width & ~1;
    const int srcH = src.height & ~1;
    const uint32_t rowBytes = static_cast<uint32_t>(srcW);
    std::vector<uint8_t> nv12(static_cast<size_t>(rowBytes) * srcH * 3 / 2);
    const std::span<uint8_t> luma{nv12.data(), static_cast<size_t>(rowBytes) * srcH};
    const std::span<uint8_t> chroma = std::span<uint8_t>{nv12}.subspan(luma.size());
    copyPlane(src, 0, src.lumaPitch, rowBytes, srcH, luma);
    copyPlane(src, src.chromaOffset, src.chromaPitch, rowBytes, srcH / 2, chroma);

    int dstW = CAPTURE_WIDTH;
    int dstH = (int)((int64_t)dstW * srcH / srcW) & ~1;
    if (dstH <= 0)
        dstH = CAPTURE_WIDTH * 9 / 16;

    SwsContext* sws = sws_getContext(
        srcW, srcH, AV_PIX_FMT_NV12,
        dstW, dstH, AV_PIX_FMT_RGBA,
        SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!sws)
        return false;

    rgba.assign((size_t)dstW * dstH * 4, 0);
    const uint8_t* srcData[4] = { luma.data(), chroma.data(), nullptr, nullptr };
    const int srcLinesize[4] = { srcW, srcW, 0, 0 };
    uint8_t* dstData[4] = { rgba.data(), nullptr, nullptr, nullptr };
    int dstLinesize[4] = { dstW * 4, 0, 0, 0 };

    int scaled = sws_scale(sws, srcData, srcLinesize, 0, srcH, dstData, dstLinesize);
    sws_freeContext(sws);

    if (scaled <= 0)
    {
        rgba.clear();
        return false;
    }

    width = dstW;
    height = dstH;
    return true;
}

void Deko3dRenderer::copyPlane(const VideoFrame& frame, size_t offset, uint32_t pitch,
                               uint32_t rowBytes, int rows, std::span<uint8_t> dst)
{
    const auto* base = static_cast<const uint8_t*>(frame.storage) + offset;
    const size_t available = frame.storageSize > offset ? frame.storageSize - offset : 0;

    for (int y = 0; y < rows; ++y)
    {
        uint8_t* out = dst.data() + static_cast<size_t>(y) * rowBytes;
        if (frame.layout == PlaneLayout::PitchLinear)
        {
            const size_t start = static_cast<size_t>(y) * pitch;
            if (start + rowBytes > available)
                return;
            std::memcpy(out, base + start, rowBytes);
            continue;
        }
        for (uint32_t x = 0; x < rowBytes; x += 16)
        {
            const size_t start = blockLinearOffset(x, static_cast<uint32_t>(y), pitch, frame.blockHeightLog2);
            const uint32_t span = std::min<uint32_t>(16, rowBytes - x);
            if (start + span > available)
                return;
            std::memcpy(out + x, base + start, span);
        }
    }
}

size_t Deko3dRenderer::blockLinearOffset(uint32_t x, uint32_t y, uint32_t pitch, uint32_t blockHeightLog2)
{
    constexpr uint32_t GobWidth = 64;
    constexpr uint32_t GobHeight = 8;
    constexpr uint32_t GobSize = GobWidth * GobHeight;

    const uint32_t blockRows = GobHeight << blockHeightLog2;
    const size_t blockSize = static_cast<size_t>(GobSize) << blockHeightLog2;
    const uint32_t gobsPerRow = pitch / GobWidth;

    const size_t blockRow = y / blockRows;
    const uint32_t gobInBlock = (y % blockRows) / GobHeight;
    const uint32_t gx = x % GobWidth;
    const uint32_t gy = y % GobHeight;

    const size_t gobOffset = ((gx / 32) * 256) + ((gy / 2) * 64) + (((gx % 32) / 16) * 32) + ((gy % 2) * 16) + (gx % 16);
    return blockRow * gobsPerRow * blockSize + (x / GobWidth) * blockSize + gobInBlock * GobSize + gobOffset;
}



}
