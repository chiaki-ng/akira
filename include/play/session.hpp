#ifndef AKIRA_SESSION_HPP
#define AKIRA_SESSION_HPP

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>

#include <libchiaking/play.hpp>
#include <switch.h>
#include <chrono>

#include "app/exception.hpp"
#include "app/ui_window.hpp"
#include "play/audio_output.hpp"
#include "play/audio_worker.hpp"
#include "play/colour_adjustments.hpp"
#include "play/share/guest_stage.hpp"
#include "play/share/host_stream.hpp"
#include "play/rumble_profile.hpp"
#include "platform/feedback/provider.hpp"
#include "play/stream_stats.hpp"
#include "play/touch_claim.hpp"
#include "play/upscaling_summary.hpp"
#include "play/video_worker.hpp"
#include "play/volume.hpp"
#include "platform/video/provider.hpp"

namespace akira::platform {
class PlatformFactory;
}

namespace akira::settings {
class DeveloperSettings;
}

namespace akira::play {

class ControllerSettings;
class HapticManager;
class InputManager;
class StreamState;

class Session final : public share::GuestStage
{
private:
    akira::platform::PlatformFactory& m_platform;
    StreamState& m_stream_state;
    app::UiWindow& m_window;
    libchiaking::platform::ThreadingProvider& m_threading;
    std::atomic<bool> quit = false;

    AudioOutput& m_audio;
    AudioOutput::Cushion m_audio_cushion = AudioOutput::Cushion::Direct;
    std::atomic<bool> m_audio_open{false};
    std::unique_ptr<HapticManager> m_haptic_manager;
    std::unique_ptr<InputManager> m_input_manager;
    std::unique_ptr<akira::platform::FeedbackProvider> m_pad_feedback;
    std::unique_ptr<akira::platform::VideoProvider> m_video;
    std::unique_ptr<VideoWorker> m_video_worker;
    std::optional<libchiaking::media::AudioDecoder> m_audio_decoder;
    std::mutex m_audio_decode_mutex;
    std::unique_ptr<AudioWorker> m_audio_worker;

    StatsOverlayMode m_stats_overlay_mode = StatsOverlayMode::Off;
    std::atomic<float> m_present_ms{0.0f};
    std::string m_connection_context;
    std::atomic<TouchClaim*> m_touch_claim{nullptr};

    std::atomic<bool> m_first_frame_received = false;
    std::atomic<bool> m_presented{false};
    std::atomic<bool> m_needs_recover{false};
    std::atomic<std::uint32_t> m_packets_since_frame{0};
    bool m_takion_version_logged = false;
    struct AudioCounts {
        std::atomic<std::uint64_t> units{0};
        std::atomic<std::uint64_t> formats{0};
        std::atomic<std::uint64_t> without_decoder{0};
        std::atomic<std::uint64_t> decode_failures{0};
        std::atomic<std::uint64_t> samples_queued{0};
    };
    AudioCounts m_audio_counts;
    std::chrono::steady_clock::time_point m_audio_counts_logged{};

    int m_requested_width = 0;
    int m_requested_height = 0;
    int m_requested_fps = 0;
    int m_requested_bitrate = 0;
    bool m_requested_hevc = false;

    std::mutex m_media_mutex;
    mutable std::mutex m_play_mutex;
    std::weak_ptr<libchiaking::play::Session> m_play;
    std::chrono::steady_clock::time_point m_stream_start_time;
    std::uint64_t m_bitrate_bytes = 0;
    std::chrono::steady_clock::time_point m_bitrate_since{};
    float m_bitrate_mbps = 0.0f;

    static constexpr std::uint32_t StallPackets = 60;
    static constexpr std::chrono::seconds BitrateWindow{ 1 };

    void frameArriving(const akira::platform::FrameInfo& frame);
    void checkForStall(akira::platform::VideoDecoder& decoder);
    float countedBitrate(std::uint64_t videoBytes);
    void playAudio(std::span<const std::byte> packet);
    bool configureAudio(const libchiaking::media::AudioFormat& format, bool raw_pcm);
    std::shared_ptr<libchiaking::play::Session> attached() const;
    static const char* refusalName(libchiaking::play::InputRefusal refusal);

public:
    Session(akira::platform::PlatformFactory& platform, StreamState& streamState, const ControllerSettings& controllers,
            const settings::DeveloperSettings& developer, app::UiWindow& window,
            libchiaking::platform::ThreadingProvider& threading, AudioOutput& audio);
    Session(const Session&) = delete;
    void operator=(const Session&) = delete;

    void applyRumbleProfile(const RumbleProfile& profile);

    ~Session() override;

    void describeStream(const libchiaking::media::StreamDescription& description) override;
    libchiaking::media::VideoResult submitVideo(const libchiaking::media::VideoUnit& unit) override;
    libchiaking::media::AudioResult submitAudio(const libchiaking::media::AudioUnit& unit) override;
    void feel(const libchiaking::controllers::ControllerFeedback& feedback) override;
    void readPad(libchiaking::controllers::ControllerInput& input) override { UpdateControllerState(input); }
    void releasePad() override { forgetTouches(); }
    [[nodiscard]] bool openGuestStream(const share::HostStream& stream, const std::string& context);
    bool initVideo(int video_width, int video_height);
    bool initAVCodec(bool hevc, bool ps5, int video_width = 0, int video_height = 0);
    bool freeVideo();
    bool initController();
    bool freeController();
    bool mainLoop();
    void UpdateControllerState(libchiaking::controllers::ControllerInput& input);
    void forgetTouches();

    void UpdateSecondaryPads(std::span<libchiaking::controllers::ControllerInput> states, uint8_t& count);
    void SetRumble(uint8_t left, uint8_t right);

    void ApplyPadFeedback(const libchiaking::controllers::ControllerFeedback& feedback);
    void HapticCB(std::span<const std::byte> pcm);
    void muteHaptics(bool muted);

    StreamStats getStreamStats();
    StatsOverlayMode getStatsOverlayMode() const { return m_stats_overlay_mode; }
    void setStatsOverlayMode(StatsOverlayMode mode) { m_stats_overlay_mode = mode; }
    void setVideoPaused(bool paused);
    void setColour(ColourAdjustments colour);
    void setVolume(Volume volume);
    [[nodiscard]] bool goHome();
    void setConnectionContext(const std::string& context);
    const std::string& connectionContext() const { return m_connection_context; }
    UpscalingSummary upscaling();
    void claimTouches(TouchClaim* claim) { m_touch_claim.store(claim, std::memory_order_release); }
    TouchClaim* touchClaim() const { return m_touch_claim.load(std::memory_order_acquire); }
    void triggerBorderFlash();
    void setRequestedProfile(int width, int height, int fps, int bitrate, bool hevc);

    bool hasReceivedFirstFrame() const { return m_first_frame_received; }
    void markStreamActive();
    void updateActualResolution(int width, int height);

    InputManager* getInputManager() { return m_input_manager.get(); }
    akira::platform::VideoRenderer* getVideoRenderer() { return m_video->renderer(); }
    const akira::platform::VideoProvider& video() const { return *m_video; }

    void attach(std::weak_ptr<libchiaking::play::Session> play);
    void detach();
    void startStreamTimer();
    void resetStreamStats();
};

}

#endif // AKIRA_SESSION_HPP
