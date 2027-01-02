#include "app/arisa/deko3d_host.hpp"

#include "app/arisa/deko3d_presenter.hpp"
#include "log/log.hpp"

#include <cstdlib>

namespace akira::app::arisa {

namespace provider = ::arisa::provider;

class Deko3dHost::Backing final : public platform::deko3d::GpuBuffer::Backing {
public:
    explicit Backing(provider::horizon::Deko3dMemory::Allocation allocation)
        : allocation(std::move(allocation))
    {
    }

    auto memblock() const -> DkMemBlock override { return allocation.memblock(); }
    auto offset() const -> std::uint32_t override { return allocation.offset(); }
    auto size() const -> std::uint32_t override { return allocation.size(); }
    auto gpuAddress() const -> DkGpuAddr override { return allocation.gpu_address(); }
    auto cpuBytes() const -> std::span<std::byte> override { return allocation.cpu_bytes(); }

private:
    provider::horizon::Deko3dMemory::Allocation allocation;
};

Deko3dHost::Deko3dHost(provider::horizon::Deko3dGpu& gpu, const provider::SurfaceProvider& surface,
    OverlayHandoff& handoff)
    : gpu(gpu)
    , surface(surface)
    , overlayHandoff(handoff)
    , privateQueue(dk::QueueMaker{gpu.device()}.setFlags(DkQueueFlags_Graphics).create())
    , imageDescriptors(reserve(gpu, imageSlots * sizeof(DkImageDescriptor), DK_IMAGE_DESCRIPTOR_ALIGNMENT))
    , samplerDescriptors(reserve(gpu, sizeof(DkSamplerDescriptor), DK_SAMPLER_DESCRIPTOR_ALIGNMENT))
{
    writeSampler();
}

Deko3dHost::~Deko3dHost()
{
    privateQueue.waitIdle();
}

auto Deko3dHost::reserve(provider::horizon::Deko3dGpu& gpu, std::uint32_t size, std::uint32_t alignment)
    -> provider::horizon::Deko3dMemory::Allocation
{
    auto allocation = gpu.memory().allocate(provider::horizon::Deko3dMemoryKind::data, size, alignment);
    if (!allocation)
    {
        log::error("[ARISA] could not allocate {} bytes for the video descriptors", size);
        std::abort();
    }
    return std::move(*allocation);
}

void Deko3dHost::writeSampler()
{
    dk::SamplerDescriptor descriptor;
    descriptor.initialize(dk::Sampler{}
        .setFilter(DkFilter_Linear, DkFilter_Linear, DkMipFilter_None)
        .setWrapMode(DkWrapMode_ClampToEdge, DkWrapMode_ClampToEdge));
    const provider::horizon::Deko3dMemory::Allocation memory = reserve(gpu, DK_MEMBLOCK_ALIGNMENT, DK_CMDMEM_ALIGNMENT);
    dk::UniqueCmdBuf commands = dk::CmdBufMaker{gpu.device()}.create();
    commands.addMemory(memory.memblock(), memory.offset(), memory.size());
    commands.pushData(samplerDescriptors.gpu_address(), &descriptor, sizeof(descriptor));
    commands.barrier(DkBarrier_None, DkInvalidateFlags_Descriptors);
    privateQueue.submitCommands(commands.finishList());
    privateQueue.waitIdle();
}

auto Deko3dHost::device() const -> dk::Device
{
    return gpu.device();
}

auto Deko3dHost::queue() const -> dk::Queue
{
    return privateQueue;
}

auto Deko3dHost::allocate(platform::deko3d::GpuBuffer::Kind kind, std::uint32_t size, std::uint32_t alignment)
    -> std::optional<platform::deko3d::GpuBuffer>
{
    using Kind = platform::deko3d::GpuBuffer::Kind;
    using provider::horizon::Deko3dMemoryKind;
    const Deko3dMemoryKind pool = kind == Kind::code ? Deko3dMemoryKind::code
        : kind == Kind::image                        ? Deko3dMemoryKind::image
                                                     : Deko3dMemoryKind::data;
    auto allocation = gpu.memory().allocate(pool, size, alignment);
    if (!allocation)
        return std::nullopt;
    return platform::deko3d::GpuBuffer{ std::make_unique<Backing>(std::move(*allocation)) };
}

auto Deko3dHost::framesInFlight() const -> std::uint32_t
{
    return framesBuffered;
}

auto Deko3dHost::displaySize() const -> DisplaySize
{
    const provider::SurfaceSize size = surface.size();
    return DisplaySize{ .width = static_cast<int>(size.width.value()), .height = static_cast<int>(size.height.value()) };
}

auto Deko3dHost::allocateImageSlot() -> std::optional<int>
{
    for (std::uint32_t slot = 0; slot < imageSlots; ++slot)
    {
        if (!usedSlots[slot])
        {
            usedSlots[slot] = true;
            return static_cast<int>(slot);
        }
    }
    log::error("[ARISA] the video pass ran out of image slots");
    return std::nullopt;
}

void Deko3dHost::freeImageSlot(int slot)
{
    if (slot >= 0 && static_cast<std::uint32_t>(slot) < imageSlots)
        usedSlots[static_cast<std::uint32_t>(slot)] = false;
}

auto Deko3dHost::writeImageSlot(dk::CmdBuf commands, int slot, const dk::ImageDescriptor& descriptor) -> bool
{
    if (slot < 0 || static_cast<std::uint32_t>(slot) >= imageSlots)
        return false;
    commands.pushData(imageDescriptors.gpu_address() + static_cast<DkGpuAddr>(slot) * sizeof(DkImageDescriptor),
        &descriptor, sizeof(DkImageDescriptor));
    return true;
}

void Deko3dHost::invalidateImageSlots(dk::CmdBuf commands)
{
    commands.barrier(DkBarrier_None, DkInvalidateFlags_Descriptors);
}

void Deko3dHost::bindDescriptors(dk::CmdBuf commands) const
{
    commands.bindImageDescriptorSet(imageDescriptors.gpu_address(), imageSlots);
    commands.bindSamplerDescriptorSet(samplerDescriptors.gpu_address(), 1);
    commands.barrier(DkBarrier_None, DkInvalidateFlags_Descriptors);
}

void Deko3dHost::waitIdle()
{
    privateQueue.waitIdle();
    Deko3dPresenter* presenter = nullptr;
    {
        const std::scoped_lock lock(presenting);
        presenter = active;
    }
    if (presenter)
        presenter->waitIdle();
}

auto Deko3dHost::present(platform::deko3d::FramePass& pass, platform::DisplayProvider& display,
    const play::Playout& playout)
    -> std::unique_ptr<platform::deko3d::Presentation>
{
    return std::make_unique<Deko3dPresenter>(*this, pass, display, playout);
}

void Deko3dHost::attach(Deko3dPresenter* presenter)
{
    const std::scoped_lock lock(presenting);
    active = presenter;
}

void Deko3dHost::detach(Deko3dPresenter* presenter)
{
    const std::scoped_lock lock(presenting);
    if (active == presenter)
        active = nullptr;
}

auto Deko3dHost::captureStream(StreamCapture::Delivery& delivery) -> bool
{
    const std::scoped_lock lock(presenting);
    if (!active || !active->takenOver())
        return false;
    active->capture(std::move(delivery));
    return true;
}

}
