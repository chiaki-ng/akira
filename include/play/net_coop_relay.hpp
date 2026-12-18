#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <netinet/in.h>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include <libchiaking/play_types.hpp>

namespace akira::play {

enum class CoopRole : uint8_t {
    None = 0,
    Host = 1,
    Guest = 2
};

enum class CoopInputMode : uint8_t {
    SharedController = 0, // Merge all Guest pads into Player 1
    SeparateP2Slot   = 1  // Route Guests 1..3 to Seats 2..4 (P2, P3, P4)
};

enum class RelayPacketType : uint8_t {
    Hello       = 0x01,
    KeyframeReq = 0x02,
    VideoChunk  = 0x03,
    AudioFrame  = 0x04,
    GuestInput  = 0x05,
    Welcome     = 0x06,
    Goodbye     = 0x07
};

#pragma pack(push, 1)
struct RelayHeader {
    uint32_t magic;       // 'AKMP' (0x414B4D50)
    uint8_t  type;        // RelayPacketType
    uint16_t seq;         // Rolling sequence
    uint16_t frame_id;    // Frame ID for fragmented H.264/HEVC access units
    uint8_t  chunk_idx;   // 0..chunk_total-1
    uint8_t  chunk_total; // Total chunks in frame
    uint16_t payload_len; // Payload bytes following header
    uint8_t  flags;       // Bit 0: 1 = HEVC, 0 = H.264; Bits 1..3: assigned player (0=Shared, 2..4=P2..P4)
    uint16_t width;
    uint16_t height;
};
#pragma pack(pop)

static constexpr uint32_t RELAY_MAGIC        = 0x414B4D50;
static constexpr size_t   RELAY_MAX_PAYLOAD  = 1320;
static constexpr uint16_t RELAY_DEFAULT_PORT = 9298;
static constexpr size_t   RELAY_MAX_GUESTS   = 3; // Up to 3 remote party members (P2, P3, P4)

class NetCoopRelay {
public:
    using VideoSink = std::function<void(std::span<const std::byte> frame)>;
    using AudioSink = std::function<void(std::span<const std::byte> packet)>;
    using KeyframeRequester = std::function<void()>;

    static NetCoopRelay& instance();
    static std::string localIpAddress();
    static void coopLog(const std::string& msg);

    NetCoopRelay() = default;
    ~NetCoopRelay();

    // Host controls
    bool startHost(uint16_t port = RELAY_DEFAULT_PORT);
    void setInputMode(CoopInputMode mode) { mode_.store(mode, std::memory_order_release); }
    bool coopResolution720p() const { return coop_res_720p_.load(std::memory_order_acquire); }
    void setCoopResolution720p(bool is720p, bool persist = true);
    std::string lastHostIp() const;
    void setLastHostIp(const std::string& ip, bool persist = true);
    void setPersistCallback(std::function<void()> on_persist);
    void clearCachedParamSets();
    bool consumeResolutionChange();
    void startRestartCountdown(int seconds = 5);
    int restartCountdownRemaining() const;
    void setHostHevc(bool hevc) { host_hevc_.store(hevc, std::memory_order_release); }
    bool isHevc() const { return host_hevc_.load(std::memory_order_acquire); }
    void setHostResolution(uint16_t w, uint16_t h) { host_w_.store(w, std::memory_order_release); host_h_.store(h, std::memory_order_release); }
    uint16_t hostWidth() const { return host_w_.load(std::memory_order_acquire); }
    uint16_t hostHeight() const { return host_h_.load(std::memory_order_acquire); }
    void setHostAudioFormat(const libchiaking::media::AudioFormat& fmt) { std::lock_guard lock(codec_mtx_); host_audio_fmt_ = fmt; has_audio_fmt_ = true; }
    bool getHostAudioFormat(libchiaking::media::AudioFormat& out) const { std::lock_guard lock(codec_mtx_); if (!has_audio_fmt_) return false; out = host_audio_fmt_; return true; }
    bool hasCodecInfo() const { return codec_known_.load(std::memory_order_acquire); }
    bool isHostDisconnected() const;
    uint32_t rxPackets() const { return rx_packets_.load(std::memory_order_acquire); }
    CoopInputMode inputMode() const { return mode_.load(std::memory_order_acquire); }

    // Guest controls
    bool startGuest(const std::string& host_ip, uint16_t port = RELAY_DEFAULT_PORT);
    void requestKeyframe();
    void stop();

    CoopRole role() const { return role_.load(std::memory_order_acquire); }
    size_t connectedGuestCount() const;
    std::string activeSlotSummary() const;
    bool isGuestConnected() const { return connectedGuestCount() > 0; }
    uint8_t assignedPlayerNumber() const { return assigned_player_.load(std::memory_order_acquire); }
    const std::string& targetIp() const { return target_ip_; }

    // Host media tee
    void cacheHeader(std::span<const std::byte> header, std::span<const std::byte> frame);
    void broadcastVideo(std::span<const std::byte> header, std::span<const std::byte> frame);
    void broadcastAudio(std::span<const std::byte> packet);

    // Host input router (Seats 0..3 -> P1..P4)
    void routeHostInputs(std::array<libchiaking::controllers::ControllerState, 4>& seats,
                         std::array<bool, 4>& has_remote_seat);

    // Guest input sender
    void sendGuestInput(const libchiaking::controllers::ControllerState& pad);

    // Callbacks
    void setGuestCallbacks(VideoSink on_video, AudioSink on_audio);
    void setHostKeyframeCallback(KeyframeRequester on_keyframe);

private:
    struct GuestSlot {
        bool active = false;
        sockaddr_in addr{};
        uint64_t last_seen_ms = 0;
        uint16_t last_input_seq = 0;
        bool has_input_seq = false;
        libchiaking::controllers::ControllerState state{};
    };

    static uint64_t nowMs();
    int findOrAssignGuestSlot(const sockaddr_in& src, uint64_t now_ms, bool allow_assign);
    void pruneStaleGuests(uint64_t now_ms);
    void sendWelcomeTo(const sockaddr_in& dst, uint8_t player_num);

    void rxLoop();
    void cacheParameterSets(const uint8_t* data, size_t size);
    void sendFragmented(RelayPacketType type, const uint8_t* data, size_t size,
                        const sockaddr_in* single_target = nullptr);
    static void mergeInto(libchiaking::controllers::ControllerState& dst,
                          const libchiaking::controllers::ControllerState& src);

    int sock_ = -1;
    std::atomic<CoopRole> role_{CoopRole::None};
    std::atomic<CoopInputMode> mode_{CoopInputMode::SharedController};
    std::atomic<bool> running_{false};
    std::atomic<uint8_t> assigned_player_{0};
    std::atomic<bool> host_hevc_{false};
    std::atomic<uint16_t> host_w_{1920};
    std::atomic<uint16_t> host_h_{1080};
    std::atomic<bool> codec_known_{false};
    std::atomic<bool> res_changed_{false};
    std::atomic<uint64_t> restart_until_ms_{0};
    std::atomic<bool> coop_res_720p_{false};
    std::atomic<bool> host_goodbye_{false};
    std::atomic<uint64_t> last_host_rx_ms_{0};
    std::atomic<uint32_t> rx_packets_{0};
    std::vector<uint8_t> rx_chunk_seen_;
    std::string target_ip_;

    sockaddr_in peer_addr_{};
    std::vector<uint8_t> tx_video_buf_;

    mutable std::mutex guests_mtx_;
    std::array<GuestSlot, RELAY_MAX_GUESTS> guests_{};

    mutable std::mutex codec_mtx_;
    libchiaking::media::AudioFormat host_audio_fmt_{};
    bool has_audio_fmt_{false};
    std::vector<uint8_t> cached_param_sets_;

    uint16_t rx_frame_id_ = 0;
    uint16_t rx_last_audio_id_ = 0xFFFF;
    uint8_t  rx_chunks_received_ = 0;
    size_t   rx_actual_size_ = 0;
    std::vector<std::byte> rx_reassembly_;

    uint16_t tx_seq_ = 0;
    uint16_t tx_frame_id_ = 0;
    uint64_t last_input_tx_ms_ = 0;
    bool has_last_sent_pad_ = false;
    libchiaking::controllers::ControllerState last_sent_pad_{};

    VideoSink guest_video_cb_;
    AudioSink guest_audio_cb_;
    KeyframeRequester host_keyframe_cb_;
    std::function<void()> persist_cb_;
    std::string last_host_ip_;
    std::thread rx_thread_;
};

} // namespace akira::play
