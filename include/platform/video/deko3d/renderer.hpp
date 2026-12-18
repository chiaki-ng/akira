#ifndef AKIRA_DEKO3D_RENDERER_HPP
#define AKIRA_DEKO3D_RENDERER_HPP

#include "platform/video/overlay_palette.hpp"
#include "platform/video/renderer.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>


#include "platform/video/deko3d/frame.hpp"
#include "platform/video/deko3d/gpu_host.hpp"
#include "platform/video/deko3d/shader.hpp"
#include "platform/video/deko3d/shader_source.hpp"

namespace akira::network {
class WireGuardManager;
}

namespace akira::play {
class StreamSettings;
class StreamState;
}

namespace akira::platform::deko3d
{

class Deko3dRenderer : public VideoRenderer, private FramePass
{
public:
    Deko3dRenderer(GpuHost& gpu, std::unique_ptr<ShaderSource> shaders, std::string decoderLabel,
        play::StreamSettings& stream, const play::StreamState& streamState, const network::WireGuardManager& wireGuard,
        const video::OverlayPalette& palette);
    ~Deko3dRenderer() override;
    Deko3dRenderer(const Deko3dRenderer&) = delete;
    Deko3dRenderer& operator=(const Deko3dRenderer&) = delete;

    bool initialize(int frame_width, int frame_height) override;
    bool isInitialized() const override { return m_initialized; }
    void draw(const VideoFrame& frame);
    void presentFrame(const VideoFrame& frame);
    void cleanup() override;
    void waitIdle() override;

    void setStreamStats(const play::StreamStats& stats) override { m_stats = stats; }
    float getRenderFPS() const override { return m_render_fps.load(std::memory_order_relaxed); }
    auto upscaling() const -> play::UpscalingSummary override;
    void setPaused(bool paused);
    void updateResolution(int width, int height) { m_frame_width = width; m_frame_height = height; }

    bool captureLastFrame(std::vector<uint8_t>& rgba, int& width, int& height) override;

    void setDithering(bool enabled);
    void setColour(const play::ColourAdjustments& colour) override;

private:
    GpuHost& m_gpu;
    const video::OverlayPalette& m_palette;
    std::unique_ptr<Presentation> m_presentation;
    std::unique_ptr<ShaderSource> m_shaders;
    std::string m_decoder_label;
    play::StreamSettings& m_stream;
    const play::StreamState& m_stream_state;
    const network::WireGuardManager& m_wire_guard;
    std::atomic<bool> m_paused{false};

    bool m_initialized = false;

    int m_frame_width = 0;
    int m_frame_height = 0;

    dk::Device m_device;
    dk::Queue m_queue;

    dk::UniqueCmdBuf m_cmdbuf;
    DkCmdList m_video_cmdlist = 0;

    GpuBuffer m_static_cmdmem;

    dk::UniqueCmdBuf m_update_cmdbuf;
    GpuBuffer m_update_cmdmem;
    uint32_t m_update_cmdmem_slice = 0;
    static constexpr unsigned UpdateCmdSliceSize = 0x1000;

    std::optional<Shader> m_vertex_shader;

    struct CachedFragmentShader {
        VideoFragmentVariant key;
        Shader shader;
    };

    const Shader* m_fragment_shader = nullptr;

    GpuBuffer m_vertex_buffer;

    dk::ImageLayout m_luma_layout;
    dk::ImageLayout m_chroma_layout;

    struct FrameFormat {
        int width = 0;
        int height = 0;
        PlaneLayout layout = PlaneLayout::BlockLinear;
        uint32_t lumaPitch = 0;
        uint32_t chromaPitch = 0;

        bool operator==(const FrameFormat& other) const = default;
    };

    FrameFormat m_frame_format;

    struct FrameMapping {
        uint64_t cacheKey = 0;
        uint64_t generation = 0;
        void* storage = nullptr;
        size_t size = 0;
        size_t chromaOffset = 0;
        dk::UniqueMemBlock memblock;
        dk::Image luma;
        dk::Image chroma;
        dk::ImageDescriptor lumaDesc;
        dk::ImageDescriptor chromaDesc;
    };

    std::vector<FrameMapping> m_frame_mappings;
    int m_current_mapping_index = -1;

    std::optional<int> m_luma_texture_id;
    std::optional<int> m_chroma_texture_id;

    bool m_textures_initialized = false;

    static FrameFormat formatOf(const VideoFrame& frame);
    bool setupTextures(const VideoFrame& frame);
    void initializePlaneLayout(dk::ImageLayout& layout, DkImageFormat format, int width, int height, uint32_t pitch) const;
    void releaseTextures();
    void dropOtherGenerations(std::uint64_t generation);
    void updateFrameBindings(const VideoFrame& frame, FrameRecorder& recorder);
    void recordStaticVideoCommands();

    auto reserve(GpuBuffer::Kind kind, std::uint32_t size, std::uint32_t alignment) -> std::optional<GpuBuffer>;
    auto loadShader(std::optional<ShaderSource::Code> code) -> std::optional<Shader>;
    bool ensureVertexShaderCompiled();
    const Shader* getOrCreateFragmentShader(const VideoFragmentVariant& key);
    bool compileVideoShaders(bool dithering);
    bool ditherUniformNeeded() const;
    void writeDitherUniform();
    void bindDitherUniform(dk::CmdBuf cmdbuf);
    static constexpr uint32_t DitherUniformBinding = 1;
    static constexpr uint32_t ColourUniformBinding = 2;
    void writeColourUniform();
    void bindColourUniform(dk::CmdBuf cmdbuf);
    GpuBuffer m_colour_uniform;
    std::mutex m_colour_mutex;
    play::ColourAdjustments m_colour;
    std::atomic<bool> m_colour_dirty{true};
    GpuBuffer m_dither_uniform;
    bool m_dithering_enabled = false;
    std::atomic<bool> m_dithering_wanted{false};
    bool m_fsr_enabled = false;
    bool m_fsr_pending = false;
    bool m_easu_enabled = false;
    bool m_rcas_enabled = false;
    bool m_fsr_supersampling = false;
    float m_fsr_sharpness = 0.2f;
    int m_display_width = 0;
    int m_display_height = 0;
    int m_fsr_target_width = 0;
    int m_fsr_target_height = 0;

    const Shader* m_fsr_easu_shader = nullptr;
    const Shader* m_fsr_rcas_shader = nullptr;
    const Shader* m_fsr_pass_shader = nullptr;
    std::vector<std::unique_ptr<CachedFragmentShader>> m_fragment_shader_cache;

    GpuBuffer m_rt_easu_handle;
    dk::Image m_rt_easu_image;
    dk::ImageLayout m_rt_easu_layout;
    dk::ImageDescriptor m_rt_easu_desc;
    std::optional<int> m_rt_easu_texture_id;

    GpuBuffer m_rt_rcas_handle;
    dk::Image m_rt_rcas_image;
    dk::ImageDescriptor m_rt_rcas_desc;
    std::optional<int> m_rt_rcas_texture_id;

    dk::UniqueCmdBuf m_fsr_static_cmdbuf;
    GpuBuffer m_fsr_static_cmdmem;
    static constexpr unsigned FsrStaticCmdSize = 0x10000;
    DkCmdList m_fsr_easu_cmdlist = 0;

    dk::UniqueCmdBuf m_fsr_rcas_cmdbuf;
    GpuBuffer m_fsr_rcas_cmdmem;
    uint32_t m_fsr_rcas_cmdmem_slice = 0;
    static constexpr unsigned FsrRcasCmdSize = 0x4000;

    GpuBuffer m_fsr_uniform_buffer;

    void initFsr();
    void cleanupFsr();
    void publishUpscaling();
    mutable std::mutex m_upscaling_mutex;
    play::UpscalingSummary m_upscaling;
    void recordFsrCommands();
    void computeFsrConstants();

    std::atomic<bool> m_frame_bound{false};

    static constexpr int CAPTURE_WIDTH = 640;
    static constexpr int FRAME_RING_SIZE = 3;
    std::mutex m_frame_ring_mutex;
    std::array<std::optional<VideoFrame>, FRAME_RING_SIZE> m_frame_ring;
    int m_frame_ring_index = 0;
    std::optional<VideoFrame> m_current_frame;

    static void copyPlane(const VideoFrame& frame, size_t offset, uint32_t pitch,
                          uint32_t rowBytes, int rows, std::span<uint8_t> dst);
    static size_t blockLinearOffset(uint32_t x, uint32_t y, uint32_t pitch, uint32_t blockHeightLog2);

    void record(FrameRecorder& frame) override;
    void renderVideo(FrameRecorder& frame);
    void recordPresentedFrame();
    std::uint64_t m_bound_mappings = 0;

    uint64_t m_render_frame_count = 0;
    std::chrono::steady_clock::time_point m_render_fps_start;
    std::atomic<float> m_render_fps{0.0f};
    bool m_render_fps_init = false;

};

}

#endif // AKIRA_DEKO3D_RENDERER_HPP
