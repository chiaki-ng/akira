#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "platform/video/deko3d/frame.hpp"
#include "platform/video/deko3d/gpu_buffer.hpp"
#include "platform/video/deko3d/gpu_host.hpp"
#include "platform/video/deko3d/image_slot.hpp"
#include "platform/video/deko3d/planes.hpp"

namespace akira::platform::deko3d {

class FrameTextures {
public:
    [[nodiscard]] static auto create(GpuHost& gpu, const VideoFrame& frame) -> std::optional<FrameTextures>;

    auto fits(const VideoFrame& frame) const -> bool { return Format::of(frame) == m_format; }
    void show(const VideoFrame& frame, FrameRecorder& recorder);
    void show(const Planes& planes, FrameRecorder& recorder);
    auto planesOf(const VideoFrame& frame) -> Planes { return m_surfaces[surfaceOf(frame)].planes; }
    void sampleFrom(dk::CmdBuf commands) const;

    auto showing() const -> bool { return m_bound; }
    auto surfaces() const -> std::size_t { return m_surfaces.size(); }
    auto takeRebinds() -> std::uint64_t;

private:
    struct Format {
        int width = 0;
        int height = 0;
        PlaneLayout layout = PlaneLayout::BlockLinear;
        std::uint32_t lumaPitch = 0;
        std::uint32_t chromaPitch = 0;

        static auto of(const VideoFrame& frame) -> Format;
        auto operator==(const Format&) const -> bool = default;
    };

    struct Surface {
        std::uint64_t cacheKey;
        std::uint64_t generation;
        void* storage;
        std::size_t size;
        std::size_t chromaOffset;
        dk::UniqueMemBlock memblock;
        Planes planes;

        auto holds(const VideoFrame& frame) const -> bool;
    };

    static constexpr std::uint32_t commandSliceSize = 0x1000;

    FrameTextures(GpuHost& gpu, const Format& format, ImageSlot luma, ImageSlot chroma, GpuBuffer commandMemory);

    auto planeLayout(DkImageFormat plane, int width, int height, std::uint32_t pitch) const -> dk::ImageLayout;
    auto surfaceOf(const VideoFrame& frame) -> std::size_t;
    auto map(const VideoFrame& frame) const -> Surface;
    void dropOtherGenerations(std::uint64_t generation);
    [[nodiscard]] auto bind(const Planes& planes, FrameRecorder& recorder) -> bool;

    std::reference_wrapper<GpuHost> m_gpu;
    Format m_format;
    ImageSlot m_luma_slot;
    ImageSlot m_chroma_slot;
    dk::ImageLayout m_luma_layout;
    dk::ImageLayout m_chroma_layout;
    GpuBuffer m_command_memory;
    dk::UniqueCmdBuf m_commands;
    std::uint32_t m_command_slice = 0;
    std::vector<Surface> m_surfaces;
    std::optional<std::size_t> m_shown;
    bool m_bound = false;
    std::uint64_t m_rebinds = 0;
};

}
