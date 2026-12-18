#ifndef AKIRA_IO_VIDEO_DECODER_HPP
#define AKIRA_IO_VIDEO_DECODER_HPP

#include <cstdint>
#include <cstddef>
#include <functional>
#include <utility>
#include <span>
#include <vector>
#include <chrono>
#include <mutex>
#include <optional>

extern "C"
{
#include <libavcodec/avcodec.h>
}

#include "util/av_wrappers.hpp"
#include "platform/video/deko3d/frame_decoder.hpp"

namespace akira::platform::nvtegra
{

class NvtegraDecoder final : public deko3d::FrameDecoder
{
public:
    using FrameReadyCallback = deko3d::FrameDecoder::FrameReadyCallback;

    NvtegraDecoder();
    ~NvtegraDecoder() override;

    // Disable copy
    NvtegraDecoder(const NvtegraDecoder&) = delete;
    NvtegraDecoder& operator=(const NvtegraDecoder&) = delete;

    void setFrameReadyCallback(FrameReadyCallback callback) override { m_frame_ready_callback = std::move(callback); }

    // Initialize codec (H.264 or HEVC for PS5)
    // For deko3d, width/height are required for NVTEGRA hardware decoder
    bool initCodec(bool hevc, bool ps5, int width, int height) override;

    // Initialize video with frame queue
    bool initVideo(int video_width, int video_height) override;

    // Decode a video packet (returns false if waiting for keyframe)
    bool decode(const AVBufferHandle& data, std::size_t size) override;

    // Flush decoder buffers and set waiting-for-keyframe state
    void flush() override;

    // Cleanup
    void cleanup() override;

    int getVideoWidth() const override { return m_video_width; }
    int getVideoHeight() const override { return m_video_height; }
    void updateResolution(int width, int height) override { m_video_width = width; m_video_height = height; }
    bool isHEVC() const override { return m_is_hevc; }
    bool isHardwareAccelerated() const override { return m_hw_accel_enabled; }

    using DecoderStats = akira::platform::VideoDecoder::Stats;

    DecoderStats getStats() const override;
    std::chrono::steady_clock::time_point lastEmitTime() const override { return m_last_emit; }
    bool lastDecodeCorrupt() const override { return m_corrupt_in_call; }

private:
    static std::optional<deko3d::VideoFrame> adoptFrame(AVFrame* frame);
    static constexpr std::uint32_t NvdecBlockHeightLog2 = 1;

    void noteDecodeSample(std::chrono::steady_clock::duration d);
    void notePacketArrival(std::chrono::steady_clock::time_point now);
    void publishStats(std::chrono::steady_clock::time_point now);

    mutable std::mutex m_stats_mutex;
    DecoderStats m_stats;
    uint64_t m_drops = 0;
    std::chrono::steady_clock::time_point m_last_emit{};
    std::chrono::steady_clock::time_point m_last_packet{};
    std::chrono::steady_clock::time_point m_window_start{};
    double m_decode_us_accum = 0.0;
    uint64_t m_decode_sample_count = 0;
    uint64_t m_frames_emitted = 0;
    uint64_t m_corrupt_frames = 0;
    bool m_corrupt_in_call = false;
    double m_interval_us_accum = 0.0;
    double m_interval_dev_accum = 0.0;
    uint64_t m_interval_count = 0;
    double m_interval_mean_us = 0.0;


    const AVCodec* m_codec = nullptr;
    AVCodecContextHandle m_codec_context;
    AVBufferRefHandle m_hw_device_ctx;
    AVFrameHandle m_tmp_frame;

    FrameReadyCallback m_frame_ready_callback;

    int m_video_width = 0;
    int m_video_height = 0;

    bool m_hw_accel_enabled = true;
    bool m_is_hevc = false;  // true for PS5 (HEVC), false for PS4 (H.264)
    bool m_waiting_for_idr = false;  // Skip packets until we get an IDR frame
    std::uint32_t m_idr_wait_count = 0;

    // Track received parameter sets (VPS/SPS/PPS)
    // Chiaki sends these separately from IDR slices
    bool m_has_vps = false;  // HEVC only
    bool m_has_sps = false;
    bool m_has_pps = false;

    bool scanNALUnits(const uint8_t* buf, size_t buf_size);
};


}

#endif // AKIRA_IO_VIDEO_DECODER_HPP
