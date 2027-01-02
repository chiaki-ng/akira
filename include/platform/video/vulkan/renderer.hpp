#ifndef AKIRA_VULKAN_RENDERER_HPP
#define AKIRA_VULKAN_RENDERER_HPP

#include "platform/video/nv12_frame.hpp"
#include "platform/video/overlay_palette.hpp"
#include "platform/video/viddec/output_memory.hpp"
#include "platform/video/renderer.hpp"
#include "platform/video/vulkan/device_handle.hpp"
#include "platform/video/vulkan/gpu_host.hpp"
#include "play/frame_queue.hpp"
#include "play/playout.hpp"
#include "play/screen_delay.hpp"
#include "play/stream_rate.hpp"

#include <vulkan/vulkan.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace akira::network
{
class WireGuardManager;
}

namespace akira::play
{
class StreamSettings;
class StreamState;
}

namespace akira::platform::vulkan
{

class VulkanRenderer final : public VideoRenderer, private FramePass
{
public:
    VulkanRenderer(GpuHost& gpu, play::StreamSettings& stream, const play::StreamState& streamState,
        const network::WireGuardManager& wireGuard, const video::OverlayPalette& palette, DisplayProvider& display);
    ~VulkanRenderer() override;
    VulkanRenderer(const VulkanRenderer&) = delete;
    VulkanRenderer& operator=(const VulkanRenderer&) = delete;

    bool initialize(int frame_width, int frame_height) override;
    bool isInitialized() const override { return m_initialized.load(std::memory_order_acquire); }
    using Frame = std::shared_ptr<const akira::platform::Nv12Frame>;

    void draw(Frame frame);
    void presentFrame(Frame frame);
    void cleanup() override;
    void waitIdle() override;

    float getRenderFPS() const override { return m_render_fps.load(std::memory_order_relaxed); }
    float getQueueMs() const override { return playout().paced ? m_screen_delay.milliseconds() : 0.0f; }
    auto upscaling() const -> play::UpscalingSummary override;
    void setPaused(bool paused) override;

    bool captureLastFrame(std::vector<uint8_t>& rgba, int& width, int& height) override;
    std::shared_ptr<akira::platform::viddec::OutputMemory> decoderOutputMemory() const;

    void setDithering(bool enabled);
    void setColour(const play::ColourAdjustments& colour) override;

private:

    using DeviceMemory = DeviceHandle<VkDeviceMemory, &vkFreeMemory>;
    using Image = DeviceHandle<VkImage, &vkDestroyImage>;
    using ImageView = DeviceHandle<VkImageView, &vkDestroyImageView>;
    using Buffer = DeviceHandle<VkBuffer, &vkDestroyBuffer>;
    using BufferView = DeviceHandle<VkBufferView, &vkDestroyBufferView>;
    using Sampler = DeviceHandle<VkSampler, &vkDestroySampler>;
    using ShaderModule = DeviceHandle<VkShaderModule, &vkDestroyShaderModule>;
    using DescriptorSetLayout = DeviceHandle<VkDescriptorSetLayout, &vkDestroyDescriptorSetLayout>;
    using DescriptorPool = DeviceHandle<VkDescriptorPool, &vkDestroyDescriptorPool>;
    using PipelineLayout = DeviceHandle<VkPipelineLayout, &vkDestroyPipelineLayout>;
    using Pipeline = DeviceHandle<VkPipeline, &vkDestroyPipeline>;
    using CommandPool = DeviceHandle<VkCommandPool, &vkDestroyCommandPool>;
    using Fence = DeviceHandle<VkFence, &vkDestroyFence>;

    enum class DecoderSampling { Unchecked, Verified, Broken };
    enum class Program { Video, Easu, Rcas, Pass, Overlay, Border };
    enum class Target { Swapchain, Offscreen };
    enum class Shader
    {
        FullscreenVertex,
        OverlayVertex,
        Video,
        Easu,
        Rcas,
        Pass,
        Overlay,
        Border,
    };
    static constexpr std::size_t ShaderCount = 8;

    struct PipelineKey
    {
        Program program = Program::Video;
        Target target = Target::Swapchain;
        bool dithering = false;

        auto operator<=>(const PipelineKey&) const = default;
    };

    struct VideoPush
    {
        std::array<std::uint32_t, 16> easu{};
        std::array<std::uint32_t, 4> planes{};
        std::array<std::uint32_t, 4> size{};
        std::array<float, 4> colour{};
    };

    struct QuadPush
    {
        std::array<float, 4> first{};
        std::array<float, 4> second{};
    };

    struct PlaneLayout
    {
        const void* backing = nullptr;
        std::size_t backingSize = 0;
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        akira::platform::Nv12Plane luma{};
        akira::platform::Nv12Plane chroma{};
        VkBuffer decoderBuffer = VK_NULL_HANDLE;

        std::uint32_t chromaWidth() const { return (width + 1) / 2; }
        std::uint32_t chromaHeight() const { return (height + 1) / 2; }
        std::size_t lumaEnd() const { return luma.offset + std::size_t{luma.pitch} * (height - 1) + width; }
        std::size_t chromaEnd() const
        {
            return chroma.offset + std::size_t{chroma.pitch} * (chromaHeight() - 1) + std::size_t{chromaWidth()} * 2;
        }
        bool operator==(const PlaneLayout& other) const
        {
            return backing == other.backing && backingSize == other.backingSize && width == other.width &&
                height == other.height && luma.offset == other.luma.offset && luma.pitch == other.luma.pitch &&
                chroma.offset == other.chroma.offset && chroma.pitch == other.chroma.pitch &&
                decoderBuffer == other.decoderBuffer;
        }
    };

    struct Capabilities
    {
        bool texelPlanes = false;
        std::uint32_t maxTexelBufferElements = 0;
        VkDeviceSize texelOffsetAlignment = 1;
    };

    struct TexelPlanes
    {
        DeviceMemory memory;
        Buffer buffer;
        BufferView luma;
        BufferView chroma;
        std::array<std::uint32_t, 4> bases{};
        void* mapped = nullptr;
        std::size_t size = 0;
    };

    class PlaneImport
    {
    public:
        PlaneImport(PlaneLayout layout, TexelPlanes planes, VkDescriptorSet set);

        const PlaneLayout& layout() const { return m_layout; }
        VkDescriptorSet descriptorSet() const { return m_set; }
        const std::array<std::uint32_t, 4>& bases() const { return m_planes.bases; }
        std::size_t copyFrom(const void* backing);

    private:
        PlaneLayout m_layout;
        TexelPlanes m_planes;
        VkDescriptorSet m_set;
    };

    class ImportCache
    {
    public:
        ImportCache(std::uint64_t generation, DescriptorPool pool);

        std::uint64_t generation() const { return m_generation; }
        VkDescriptorPool pool() const { return m_pool.get(); }
        PlaneImport* find(std::uint32_t slot);
        PlaneImport& store(std::uint32_t slot, std::unique_ptr<PlaneImport> import);
        bool failed(std::uint32_t slot) const;
        void markFailed(std::uint32_t slot);

    private:
        std::uint64_t m_generation;
        DescriptorPool m_pool;
        std::array<std::unique_ptr<PlaneImport>, akira::platform::Nv12Frame::SlotCount> m_slots;
        std::array<bool, akira::platform::Nv12Frame::SlotCount> m_failed{};
    };

    class RenderTarget
    {
    public:
        RenderTarget(DeviceMemory memory, Image image, ImageView view, VkExtent2D extent, VkDescriptorSet set);

        VkImage image() const { return m_image.get(); }
        VkImageView view() const { return m_view.get(); }
        VkExtent2D extent() const { return m_extent; }
        VkDescriptorSet descriptorSet() const { return m_set; }

    private:
        DeviceMemory m_memory;
        Image m_image;
        ImageView m_view;
        VkExtent2D m_extent;
        VkDescriptorSet m_set;
    };

    struct FsrConfig
    {
        bool easu = false;
        bool rcas = false;
        bool supersampling = false;
        bool rcasTarget = false;
        bool dithering = false;
        float sharpness = 0.2f;
        int inputWidth = 0;
        int inputHeight = 0;
        int targetWidth = 0;
        int targetHeight = 0;
        VkExtent2D display{};
        std::array<std::uint32_t, 16> easuConstants{};
        std::array<std::uint32_t, 4> rcasConstants{};
    };

    using FsrSummary = play::UpscalingSummary;

    class FsrState
    {
    public:
        FsrState(FsrConfig config, DescriptorPool pool, RenderTarget easu, std::optional<RenderTarget> rcas);

        const FsrConfig& config() const { return m_config; }
        const RenderTarget& easuTarget() const { return m_easu; }
        const RenderTarget* rcasTarget() const { return m_rcas ? &*m_rcas : nullptr; }

    private:
        FsrConfig m_config;
        DescriptorPool m_pool;
        RenderTarget m_easu;
        std::optional<RenderTarget> m_rcas;
    };

    class OverlayTarget
    {
    public:
        OverlayTarget(DescriptorPool pool, std::array<RenderTarget, 2> colors, RenderTarget stencil);

        const RenderTarget& color(int index) const { return m_colors[static_cast<std::size_t>(index)]; }
        const RenderTarget& stencil() const { return m_stencil; }
        VkExtent2D extent() const { return m_colors[0].extent(); }

    private:
        DescriptorPool m_pool;
        std::array<RenderTarget, 2> m_colors;
        RenderTarget m_stencil;
    };

    struct SharedObjects
    {
        std::array<ShaderModule, ShaderCount> shaders;
        Sampler sampler;
        DescriptorSetLayout texelSetLayout;
        DescriptorSetLayout textureSetLayout;
        PipelineLayout texelPipelineLayout;
        PipelineLayout texturePipelineLayout;
        std::map<PipelineKey, Pipeline> pipelines;
    };

    struct Retired
    {
        Frame frame;
        std::shared_ptr<ImportCache> cache;
        std::shared_ptr<FsrState> fsr;
        std::shared_ptr<OverlayTarget> overlay;
    };

    static constexpr int CAPTURE_WIDTH = 640;
    static constexpr VkFormat OffscreenFormat = VK_FORMAT_R8G8B8A8_UNORM;
    static constexpr std::uint32_t SamplingProbeRows = 16;
    static constexpr std::uint64_t SamplingProbeTimeoutNs = 1'000'000'000;

    static bool succeeded(VkResult result, std::string_view what);
    static VkImageAspectFlags stencilAspect(VkFormat format);
    static void imageBarrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect, VkImageLayout oldLayout,
        VkImageLayout newLayout, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage,
        VkAccessFlags2 dstAccess);
    static void setViewport(VkCommandBuffer cmd, VkExtent2D extent);
    FsrConfig fsrConfig(int inputWidth, int inputHeight, VkExtent2D display) const;

    static VkShaderStageFlags pushStages(Program program);

    bool queryCapabilities();
    bool queryTexelPlanes() const;
    bool createSharedObjects();
    std::optional<ShaderModule> createShaderModule(std::span<const std::uint32_t> code) const;
    std::optional<DescriptorSetLayout> createSetLayout(VkDescriptorType type, std::uint32_t bindings) const;
    std::optional<PipelineLayout> createPipelineLayout(VkDescriptorSetLayout setLayout, VkShaderStageFlags stages,
        std::uint32_t pushSize) const;
    std::optional<DescriptorPool> createDescriptorPool(VkDescriptorType type, std::uint32_t sets,
        std::uint32_t descriptors) const;
    std::optional<VkDescriptorSet> allocateSet(VkDescriptorPool pool, VkDescriptorSetLayout layout) const;
    std::optional<RenderTarget> createRenderTarget(VkExtent2D extent, VkFormat format, VkImageUsageFlags usage,
        VkImageAspectFlags aspect, VkDescriptorPool pool) const;
    std::optional<VkDeviceSize> hostSize(const PlaneLayout& layout) const;
    std::optional<TexelPlanes> stagingTexelPlanes(const PlaneLayout& layout, VkDeviceSize size) const;
    std::optional<TexelPlanes> texelViews(const PlaneLayout& layout, VkBuffer buffer) const;
    std::unique_ptr<PlaneImport> importPlanes(const PlaneLayout& layout, VkDeviceSize size, ImportCache& cache) const;
    std::shared_ptr<ImportCache> createImportCache(std::uint64_t generation) const;
    PlaneLayout planeLayout(const akira::platform::Nv12Frame& frame) const;
    bool decoderSamplingMatches(const PlaneLayout& layout);
    PlaneImport* acquireImport(const Frame& frame);
    VkPipelineLayout layoutFor(const PipelineKey& key) const;
    VkPipeline pipeline(const PipelineKey& key);
    std::optional<Pipeline> createPipeline(const PipelineKey& key) const;
    std::shared_ptr<FsrState> createFsr(const FsrConfig& config) const;
    void publishFsrSummary(const FsrState* fsr);
    void retire(Retired retired);

    void record(FrameRecorder& frame) override;
    void advance(const play::Advance& advance) override { m_frames.advance(advance.discarded); }
    void forget() override { m_frames.clear(); }
    auto playout() const -> play::Playout;
    void renderVideo(FrameRecorder& frame);
    void recordAcquire(FrameRecorder& frame, const PlaneImport& import);
    void drawVideoFsr(FrameRecorder& frame, const PlaneImport& import, const FsrState& fsr, VideoPush push);
    void drawPass(VkCommandBuffer cmd, const PipelineKey& key, VkExtent2D extent, VkDescriptorSet set,
        std::span<const std::byte> push);
    void renderOffscreen(VkCommandBuffer cmd, const RenderTarget& target, const PipelineKey& key, VkDescriptorSet set,
        std::span<const std::byte> push);
    void recordPresentedFrame();

    GpuHost& m_gpu;
    play::StreamSettings& m_stream;
    const play::StreamState& m_stream_state;
    const network::WireGuardManager& m_wire_guard;
    const video::OverlayPalette& m_palette;
    DisplayProvider& m_display;
    std::unique_ptr<Presentation> m_presentation;
    std::atomic<bool> m_initialized{false};
    std::atomic<bool> m_paused{false};
    std::atomic<bool> m_dithering_enabled{false};
    mutable std::mutex m_colour_mutex;
    play::ColourAdjustments m_colour;

    VkDevice m_device = VK_NULL_HANDLE;
    Capabilities m_caps;
    DecoderSampling m_decoder_sampling = DecoderSampling::Unchecked;

    SharedObjects m_shared;

    std::mutex m_render_mutex;
    std::shared_ptr<ImportCache> m_cache;
    std::shared_ptr<FsrState> m_fsr;
    bool m_fsr_pending = false;
    int m_configured_width = 0;
    int m_configured_height = 0;

    mutable std::mutex m_fsr_summary_mutex;
    FsrSummary m_fsr_summary;

    std::mutex m_frame_mutex;
    play::FrameQueue<Frame> m_frames;
    play::ScreenDelay m_screen_delay;
    play::StreamRate m_stream_rate;
    Frame m_last_frame;
    std::atomic<bool> m_frame_bound{false};

    std::uint64_t m_render_frame_count = 0;
    std::chrono::steady_clock::time_point m_render_fps_start;
    std::atomic<float> m_render_fps{0.0f};
    std::int64_t m_drawn_timestamp = -1;
    std::uint32_t m_drawn_slot = 0;
    bool m_render_fps_init = false;

    std::uint64_t m_copied_frames = 0;
    std::uint64_t m_copied_bytes = 0;
    std::uint64_t m_imported_frames = 0;

    std::atomic<float> m_overlay_norm_x{-1.0f};
    std::atomic<float> m_overlay_norm_y{-1.0f};
};

}

#endif
