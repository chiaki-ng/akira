#include "platform/video/deko3d/frame_textures.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

#include "log/log.hpp"

namespace akira::platform::deko3d {

auto FrameTextures::Format::of(const VideoFrame& frame) -> Format
{
    Format format{ .width = frame.width, .height = frame.height, .layout = frame.layout };
    if (frame.layout == PlaneLayout::PitchLinear)
    {
        format.lumaPitch = frame.lumaPitch;
        format.chromaPitch = frame.chromaPitch;
    }
    return format;
}

auto FrameTextures::Surface::holds(const VideoFrame& frame) const -> bool
{
    return cacheKey == frame.cacheKey && storage == frame.storage && size == frame.storageSize
        && chromaOffset == frame.chromaOffset;
}

auto FrameTextures::create(GpuHost& gpu, const VideoFrame& frame) -> std::optional<FrameTextures>
{
    std::optional<ImageSlot> luma = ImageSlot::claim(gpu);
    std::optional<ImageSlot> chroma = ImageSlot::claim(gpu);
    std::optional<GpuBuffer> commandMemory
        = gpu.allocate(GpuBuffer::Kind::data, commandSliceSize * gpu.framesInFlight(), DK_CMDMEM_ALIGNMENT);
    if (!luma || !chroma || !commandMemory)
    {
        log::error("FrameTextures: no GPU memory or image slots for {}x{} frames", frame.width, frame.height);
        return std::nullopt;
    }
    return FrameTextures{ gpu, Format::of(frame), std::move(*luma), std::move(*chroma), std::move(*commandMemory) };
}

FrameTextures::FrameTextures(GpuHost& gpu, const Format& format, ImageSlot luma, ImageSlot chroma,
    GpuBuffer commandMemory)
    : m_gpu(gpu)
    , m_format(format)
    , m_luma_slot(std::move(luma))
    , m_chroma_slot(std::move(chroma))
    , m_luma_layout(planeLayout(DkImageFormat_R8_Unorm, format.width, format.height, format.lumaPitch))
    , m_chroma_layout(planeLayout(DkImageFormat_RG8_Unorm, format.width / 2, format.height / 2, format.chromaPitch))
    , m_command_memory(std::move(commandMemory))
    , m_commands(dk::CmdBufMaker{ gpu.device() }.create())
{
    log::info("FrameTextures: frame={}x{}, pitch_linear={}, pitch={}/{}, luma_id={}, chroma_id={}", format.width,
        format.height, format.layout == PlaneLayout::PitchLinear, format.lumaPitch, format.chromaPitch,
        m_luma_slot.id(), m_chroma_slot.id());
}

auto FrameTextures::planeLayout(DkImageFormat plane, int width, int height, std::uint32_t pitch) const
    -> dk::ImageLayout
{
    dk::ImageLayoutMaker maker{ m_gpu.get().device() };
    maker.setType(DkImageType_2D).setFormat(plane).setDimensions(width, height, 1);
    if (m_format.layout == PlaneLayout::PitchLinear)
        maker.setFlags(DkImageFlags_PitchLinear | DkImageFlags_Usage2DEngine).setPitchStride(pitch);
    else
        maker.setFlags(DkImageFlags_UsageLoadStore | DkImageFlags_Usage2DEngine | DkImageFlags_UsageVideo);
    dk::ImageLayout layout;
    maker.initialize(layout);
    return layout;
}

auto FrameTextures::map(const VideoFrame& frame) const -> Surface
{
    Surface surface{
        .cacheKey = frame.cacheKey,
        .generation = frame.generation,
        .storage = frame.storage,
        .size = frame.storageSize,
        .chromaOffset = frame.chromaOffset,
        .memblock = dk::MemBlockMaker{ m_gpu.get().device(), static_cast<std::uint32_t>(frame.storageSize) }
                        .setFlags(DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image)
                        .setStorage(frame.storage)
                        .create(),
        .planes = {},
    };
    dk::Image luma;
    dk::Image chroma;
    luma.initialize(m_luma_layout, surface.memblock, 0);
    chroma.initialize(m_chroma_layout, surface.memblock, static_cast<std::uint32_t>(frame.chromaOffset));
    surface.planes.luma.initialize(luma);
    surface.planes.chroma.initialize(chroma);
    return surface;
}

void FrameTextures::dropOtherGenerations(std::uint64_t generation)
{
    const auto stale = [generation](const Surface& surface) { return surface.generation != generation; };
    if (std::ranges::none_of(m_surfaces, stale))
        return;
    m_gpu.get().waitIdle();
    std::erase_if(m_surfaces, stale);
    m_shown.reset();
    m_bound = false;
}

auto FrameTextures::surfaceOf(const VideoFrame& frame) -> std::size_t
{
    const auto known = std::ranges::find_if(m_surfaces, [&frame](const Surface& each) { return each.holds(frame); });
    if (known != m_surfaces.end())
        return static_cast<std::size_t>(std::distance(m_surfaces.begin(), known));
    dropOtherGenerations(frame.generation);
    m_surfaces.push_back(map(frame));
    return m_surfaces.size() - 1;
}

void FrameTextures::show(const VideoFrame& frame, FrameRecorder& recorder)
{
    const std::size_t wanted = surfaceOf(frame);
    if (m_shown == wanted)
        return;
    if (bind(m_surfaces[wanted].planes, recorder))
        m_shown = wanted;
}

void FrameTextures::show(const Planes& planes, FrameRecorder& recorder)
{
    if (bind(planes, recorder))
        m_shown.reset();
}

auto FrameTextures::bind(const Planes& planes, FrameRecorder& recorder) -> bool
{
    m_commands.clear();
    m_commands.addMemory(m_command_memory.memblock(), m_command_memory.offset() + m_command_slice * commandSliceSize,
        commandSliceSize);
    m_command_slice = (m_command_slice + 1) % m_gpu.get().framesInFlight();

    const bool luma = m_gpu.get().writeImageSlot(m_commands, m_luma_slot.id(), planes.luma);
    const bool chroma = m_gpu.get().writeImageSlot(m_commands, m_chroma_slot.id(), planes.chroma);
    if (luma && chroma)
    {
        m_gpu.get().invalidateImageSlots(m_commands);
        m_bound = true;
        ++m_rebinds;
    }
    else
        log::error("FrameTextures: failed to bind luma/chroma descriptors (luma={}, chroma={})", luma, chroma);

    recorder.run(m_commands.finishList());
    return luma && chroma;
}

void FrameTextures::sampleFrom(dk::CmdBuf commands) const
{
    commands.bindTextures(DkStage_Fragment, 0, dkMakeTextureHandle(m_luma_slot.id(), 0));
    commands.bindTextures(DkStage_Fragment, 1, dkMakeTextureHandle(m_chroma_slot.id(), 0));
}

auto FrameTextures::takeRebinds() -> std::uint64_t
{
    return std::exchange(m_rebinds, 0);
}

}
