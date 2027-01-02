#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <vector>

#include "platform/video/deko3d/frame_generation_provider.hpp"
#include "platform/video/deko3d/gpu_buffer.hpp"
#include "platform/video/deko3d/gpu_host.hpp"
#include "platform/video/deko3d/planes.hpp"
#include "platform/video/deko3d/shader.hpp"
#include "platform/video/deko3d/shader_source.hpp"
#include "play/generation_timing.hpp"

namespace akira::platform::deko3d {

class BlockMatchGenerator final : public FrameGenerator {
public:
    using Failure = FrameGenerationProvider::Failure;
    using Size = FrameGenerationProvider::Size;

    [[nodiscard]] static auto create(GpuHost& gpu, ShaderSource& shaders, Size picture, std::uint32_t shrink,
        std::uint32_t mostBetween)
        -> std::expected<std::unique_ptr<FrameGenerator>, Failure>;

    ~BlockMatchGenerator() override;
    BlockMatchGenerator(const BlockMatchGenerator&) = delete;
    BlockMatchGenerator& operator=(const BlockMatchGenerator&) = delete;

    [[nodiscard]] auto between(const Planes& earlier, const Planes& later, std::uint32_t count)
        -> std::vector<Between> override;
    [[nodiscard]] auto takeCost() -> std::optional<play::GenerationTiming::Steps> override;
    auto stepNames() const -> StepNames override { return { "shrink", "search", "choose", "build" }; }
    void waitIdle() override;

private:
    static constexpr std::size_t levelCount = 4;
    static constexpr std::size_t jobCount = 3;
    static constexpr std::uint32_t commandBytes = 0x10000;
    static constexpr std::uint32_t stampBytes = 16;
    static constexpr std::size_t stampCount = play::GenerationTiming::stepCount + 1;
    static constexpr std::uint32_t groupSize = 8;
    static constexpr std::uint32_t coarseCell = 8;
    static constexpr std::uint32_t fineCell = 4;

    enum Input : std::uint32_t {
        earlierLuma,
        laterLuma,
        earlierChroma,
        laterChroma,
        inputCount,
    };

    struct Shaders {
        Shader shrink;
        Shader search;
        Shader settle;
        Shader choose;
        Shader buildLuma;
        Shader buildChroma;
    };

    struct SearchLevel {
        std::array<float, 2> pictureSize;
        float spacing;
        float coarserScale;
        float reach;
        float smoothness;
        float hasCoarser;
    };

    struct Texture {
        GpuBuffer memory;
        dk::Image image;
        Size size{};
        std::uint32_t sampled = 0;
        std::uint32_t stored = 0;
    };

    struct Level {
        Texture earlier;
        Texture later;
        Texture found;
        Texture settled;
    };

    struct Output {
        Texture luma;
        Texture chroma;
        Planes planes;
        dk::Fence ready{};
    };

    struct Job {
        GpuBuffer commandMemory;
        GpuBuffer stamps;
        dk::UniqueCmdBuf commands;
        std::vector<Output> outputs;
        dk::Fence done{};
        bool pending = false;
        bool measured = true;
    };

    BlockMatchGenerator(GpuHost& gpu, Shaders shaders, std::uint32_t shrink, std::uint32_t mostBetween);

    static auto loadShaders(GpuHost& gpu, ShaderSource& source) -> std::optional<Shaders>;
    [[nodiscard]] auto reserve(Size picture) -> bool;
    [[nodiscard]] auto reserveTexture(Texture& texture, DkImageFormat format, Size size) -> bool;
    void describeTextures();
    void writeSearchLevels();
    void writeMoments();
    static auto momentIndex(std::uint32_t index, std::uint32_t count) -> std::uint32_t { return count * (count - 1) / 2 + index; }
    auto textures() -> std::vector<std::reference_wrapper<Texture>>;
    void stamp(dk::CmdBuf commands, const Job& job, std::size_t index);
    void recordMotion(dk::CmdBuf commands, const Job& job, const Planes& earlier, const Planes& later);
    void recordOutput(dk::CmdBuf commands, const Output& output, std::uint32_t index, std::uint32_t count);
    void dispatch(dk::CmdBuf commands, const Shader& shader, std::initializer_list<std::uint32_t> sampled,
        const Texture& output);

    GpuHost& m_gpu;
    Shaders m_shaders;
    std::uint32_t m_shrink;
    std::uint32_t m_most_between;
    dk::UniqueQueue m_queue;
    GpuBuffer m_descriptors;
    GpuBuffer m_sampler;
    GpuBuffer m_search_levels;
    GpuBuffer m_moments;
    std::array<Level, levelCount> m_levels;
    Texture m_chosen;
    std::array<Job, jobCount> m_jobs;
    std::uint32_t m_descriptor_count = inputCount;
    std::size_t m_next = 0;
};

}
