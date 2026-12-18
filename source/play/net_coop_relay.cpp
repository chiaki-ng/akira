#include "play/net_coop_relay.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <sys/socket.h>
#include <unistd.h>

#include "log/log.hpp"

namespace akira::play {

namespace {
constexpr uint64_t GUEST_TIMEOUT_MS = 20000;

#pragma pack(push, 1)
struct WireTouch {
    int8_t id = -1;
    uint16_t x = 0;
    uint16_t y = 0;
};

struct WirePadState {
    uint32_t buttons = 0;
    uint8_t l2 = 0;
    uint8_t r2 = 0;
    int16_t left_x = 0;
    int16_t left_y = 0;
    int16_t right_x = 0;
    int16_t right_y = 0;
    WireTouch touches[2]{};
};
#pragma pack(pop)

WirePadState packPad(const libchiaking::controllers::ControllerState& s) {
    WirePadState w{};
    w.buttons = s.buttons;
    w.l2 = s.l2;
    w.r2 = s.r2;
    w.left_x = s.left_x;
    w.left_y = s.left_y;
    w.right_x = s.right_x;
    w.right_y = s.right_y;
    for (size_t i = 0; i < 2; ++i) {
        w.touches[i].id = s.touches[i].id;
        w.touches[i].x = s.touches[i].x;
        w.touches[i].y = s.touches[i].y;
    }
    return w;
}

libchiaking::controllers::ControllerState unpackPad(const WirePadState& w) {
    libchiaking::controllers::ControllerState s{};
    s.buttons = w.buttons;
    s.l2 = w.l2;
    s.r2 = w.r2;
    s.left_x = w.left_x;
    s.left_y = w.left_y;
    s.right_x = w.right_x;
    s.right_y = w.right_y;
    for (size_t i = 0; i < 2; ++i) {
        s.touches[i].id = w.touches[i].id;
        s.touches[i].x = w.touches[i].x;
        s.touches[i].y = w.touches[i].y;
    }
    return s;
}

bool sameEndpoint(const sockaddr_in& a, const sockaddr_in& b) {
    return a.sin_addr.s_addr == b.sin_addr.s_addr;
}
} // namespace

uint64_t NetCoopRelay::nowMs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

void NetCoopRelay::coopLog(const std::string&) {
}

void NetCoopRelay::cacheHeader(std::span<const std::byte> header, std::span<const std::byte> frame) {
    if (!header.empty()) {
        std::lock_guard lock(codec_mtx_);
        if (cached_param_sets_.empty()) {
            cached_param_sets_.assign(
                reinterpret_cast<const uint8_t*>(header.data()),
                reinterpret_cast<const uint8_t*>(header.data()) + header.size());
        }
    } else if (!frame.empty()) {
        cacheParameterSets(reinterpret_cast<const uint8_t*>(frame.data()), frame.size());
    }
}

NetCoopRelay& NetCoopRelay::instance() {
    static NetCoopRelay inst;
    return inst;
}

void NetCoopRelay::setPersistCallback(std::function<void()> on_persist) {
    std::lock_guard lock(codec_mtx_);
    persist_cb_ = std::move(on_persist);
}

void NetCoopRelay::setCoopResolution720p(bool is720p, bool persist) {
    coop_res_720p_.store(is720p, std::memory_order_release);
    if (!persist) return;
    std::function<void()> cb;
    {
        std::lock_guard lock(codec_mtx_);
        cb = persist_cb_;
    }
    if (cb) cb();
}

std::string NetCoopRelay::lastHostIp() const {
    std::lock_guard lock(codec_mtx_);
    return last_host_ip_;
}

void NetCoopRelay::setLastHostIp(const std::string& ip, bool persist) {
    std::function<void()> cb;
    {
        std::lock_guard lock(codec_mtx_);
        if (last_host_ip_ == ip) return;
        last_host_ip_ = ip;
        if (persist) cb = persist_cb_;
    }
    if (cb) cb();
}

void NetCoopRelay::clearCachedParamSets() {
    std::lock_guard lock(codec_mtx_);
    cached_param_sets_.clear();
}

bool NetCoopRelay::consumeResolutionChange() {
    return res_changed_.exchange(false, std::memory_order_acq_rel);
}

void NetCoopRelay::startRestartCountdown(int seconds) {
    restart_until_ms_.store(nowMs() + static_cast<uint64_t>(seconds) * 1000ULL, std::memory_order_release);
}

int NetCoopRelay::restartCountdownRemaining() const {
    const uint64_t until = restart_until_ms_.load(std::memory_order_acquire);
    if (until == 0) return 0;
    const uint64_t now = nowMs();
    if (now >= until) return 0;
    return static_cast<int>((until - now + 999ULL) / 1000ULL);
}

std::string NetCoopRelay::localIpAddress() {
    int s = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return {};
    sockaddr_in probe{};
    probe.sin_family = AF_INET;
    probe.sin_port = htons(53);
    ::inet_pton(AF_INET, "192.168.0.1", &probe.sin_addr);
    std::string ip;
    if (::connect(s, reinterpret_cast<const sockaddr*>(&probe), sizeof(probe)) == 0) {
        sockaddr_in local{};
        socklen_t len = sizeof(local);
        if (::getsockname(s, reinterpret_cast<sockaddr*>(&local), &len) == 0) {
            char buf[INET_ADDRSTRLEN]{};
            if (::inet_ntop(AF_INET, &local.sin_addr, buf, sizeof(buf))) {
                ip = buf;
            }
        }
    }
    ::close(s);
    if (ip == "0.0.0.0" || ip == "127.0.0.1") return {};
    return ip;
}

NetCoopRelay::~NetCoopRelay() {
    stop();
}

std::string NetCoopRelay::activeSlotSummary() const {
    const uint64_t now = nowMs();
    std::lock_guard lock(guests_mtx_);
    std::string res = "P1";
    for (size_t i = 0; i < RELAY_MAX_GUESTS; ++i) {
        if (guests_[i].active && (now - guests_[i].last_seen_ms) <= GUEST_TIMEOUT_MS) {
            res += ", P" + std::to_string(i + 2);
        }
    }
    return res;
}

bool NetCoopRelay::isHostDisconnected() const {
    if (role_.load(std::memory_order_acquire) != CoopRole::Guest) return false;
    if (host_goodbye_.load(std::memory_order_acquire)) return true;
    const uint64_t last = last_host_rx_ms_.load(std::memory_order_acquire);
    if (last == 0) return false;
    return (nowMs() - last) > 20000;
}

size_t NetCoopRelay::connectedGuestCount() const {
    if (role_.load(std::memory_order_acquire) == CoopRole::Guest) {
        return codec_known_.load(std::memory_order_acquire) ? 1 : 0;
    }
    const uint64_t now = nowMs();
    std::lock_guard lock(guests_mtx_);
    size_t count = 0;
    for (const auto& g : guests_) {
        if (g.active && (now - g.last_seen_ms) <= GUEST_TIMEOUT_MS) {
            ++count;
        }
    }
    return count;
}

void NetCoopRelay::pruneStaleGuests(uint64_t now_ms) {
    for (auto& g : guests_) {
        if (g.active && (now_ms - g.last_seen_ms) > GUEST_TIMEOUT_MS) {
            g.active = false;
            g.state = libchiaking::controllers::ControllerState{};
        }
    }
}

int NetCoopRelay::findOrAssignGuestSlot(const sockaddr_in& src, uint64_t now_ms, bool allow_assign) {
    pruneStaleGuests(now_ms);
    for (size_t i = 0; i < RELAY_MAX_GUESTS; ++i) {
        if (guests_[i].active && sameEndpoint(guests_[i].addr, src)) {
            guests_[i].last_seen_ms = now_ms;
            return static_cast<int>(i);
        }
    }
    if (!allow_assign) return -1;
    for (size_t i = 0; i < RELAY_MAX_GUESTS; ++i) {
        if (!guests_[i].active) {
            guests_[i].active = true;
            guests_[i].addr = src;
            guests_[i].last_seen_ms = now_ms;
            guests_[i].state = libchiaking::controllers::ControllerState{};
            return static_cast<int>(i);
        }
    }
    return -1;
}

void NetCoopRelay::sendWelcomeTo(const sockaddr_in& dst, uint8_t player_num) {
    if (sock_ < 0) return;
    uint8_t flags = static_cast<uint8_t>(host_hevc_.load(std::memory_order_acquire) ? 1 : 0);
    flags |= static_cast<uint8_t>((player_num & 0x07) << 1);
    RelayHeader welcome{
        RELAY_MAGIC,
        static_cast<uint8_t>(RelayPacketType::Welcome),
        tx_seq_++,
        0, 0, 1, 0,
        flags,
        host_w_.load(std::memory_order_acquire),
        host_h_.load(std::memory_order_acquire)
    };
    ::sendto(sock_, &welcome, sizeof(welcome), 0,
             reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
}

bool NetCoopRelay::startHost(uint16_t port) {
    stop();

    sock_ = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (sock_ < 0) {
        log::error("[COOP] Failed to open host UDP socket");
        return false;
    }
    int sockbuf = 512 * 1024;
    ::setsockopt(sock_, SOL_SOCKET, SO_SNDBUF, &sockbuf, sizeof(sockbuf));
    ::setsockopt(sock_, SOL_SOCKET, SO_RCVBUF, &sockbuf, sizeof(sockbuf));

    sockaddr_in bind_addr{};
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_addr.s_addr = INADDR_ANY;
    bind_addr.sin_port = htons(port);

    if (::bind(sock_, reinterpret_cast<sockaddr*>(&bind_addr), sizeof(bind_addr)) < 0) {
        log::error("[COOP] Failed to bind UDP port {}", port);
        ::close(sock_);
        sock_ = -1;
        return false;
    }

    {
        std::lock_guard lock(guests_mtx_);
        for (auto& g : guests_) {
            g = GuestSlot{};
        }
    }

    role_.store(CoopRole::Host, std::memory_order_release);
    running_.store(true, std::memory_order_release);
    rx_thread_ = std::thread(&NetCoopRelay::rxLoop, this);
    return true;
}

bool NetCoopRelay::startGuest(const std::string& host_ip, uint16_t port) {
    stop();

    sock_ = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (sock_ < 0) return false;
    int rcvbuf = 1024 * 1024;
    ::setsockopt(sock_, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof(rcvbuf));

    std::memset(&peer_addr_, 0, sizeof(peer_addr_));
    peer_addr_.sin_family = AF_INET;
    peer_addr_.sin_port = htons(port);
    if (::inet_pton(AF_INET, host_ip.c_str(), &peer_addr_.sin_addr) != 1) {
        log::error("[COOP] Invalid host IP: {}", host_ip);
        ::close(sock_);
        sock_ = -1;
        return false;
    }

    target_ip_ = host_ip;
    setLastHostIp(host_ip, true);
    assigned_player_.store(0, std::memory_order_release);
    host_goodbye_.store(false, std::memory_order_release);
    last_host_rx_ms_.store(0, std::memory_order_release);
    role_.store(CoopRole::Guest, std::memory_order_release);
    running_.store(true, std::memory_order_release);
    rx_thread_ = std::thread(&NetCoopRelay::rxLoop, this);

    RelayHeader hello{RELAY_MAGIC, static_cast<uint8_t>(RelayPacketType::Hello), 0, 0, 0, 1, 0};
    ::sendto(sock_, &hello, sizeof(hello), 0,
             reinterpret_cast<sockaddr*>(&peer_addr_), sizeof(peer_addr_));
    return true;
}

void NetCoopRelay::requestKeyframe() {
    if (role_.load(std::memory_order_acquire) != CoopRole::Guest || sock_ < 0) return;
    RelayHeader req{RELAY_MAGIC, static_cast<uint8_t>(RelayPacketType::KeyframeReq), tx_seq_++, 0, 0, 1, 0, 0};
    ::sendto(sock_, &req, sizeof(req), 0,
             reinterpret_cast<sockaddr*>(&peer_addr_), sizeof(peer_addr_));
}

void NetCoopRelay::stop() {
    if (role_.load(std::memory_order_acquire) == CoopRole::Host && sock_ >= 0) {
        std::array<sockaddr_in, RELAY_MAX_GUESTS> targets{};
        size_t count = 0;
        {
            std::lock_guard lock(guests_mtx_);
            for (const auto& g : guests_) {
                if (g.active) targets[count++] = g.addr;
            }
        }
        if (count > 0) {
            RelayHeader bye{RELAY_MAGIC, static_cast<uint8_t>(RelayPacketType::Goodbye), tx_seq_++, 0, 0, 1, 0, 0, 0, 0};
            for (int repeat = 0; repeat < 3; ++repeat) {
                for (size_t t = 0; t < count; ++t) {
                    ::sendto(sock_, &bye, sizeof(bye), 0,
                             reinterpret_cast<const sockaddr*>(&targets[t]), sizeof(targets[t]));
                }
            }
        }
    }
    running_.store(false, std::memory_order_release);
    if (sock_ >= 0) {
        ::shutdown(sock_, SHUT_RDWR);
        ::close(sock_);
        sock_ = -1;
    }
    if (rx_thread_.joinable()) {
        rx_thread_.join();
    }
    {
        std::lock_guard lock(guests_mtx_);
        for (auto& g : guests_) {
            g = GuestSlot{};
        }
    }
    {
        std::lock_guard lock(codec_mtx_);
        guest_video_cb_ = nullptr;
        guest_audio_cb_ = nullptr;
    }
    rx_frame_id_ = 0;
    rx_last_audio_id_ = 0xFFFF;
    rx_chunks_received_ = 0;
    rx_actual_size_ = 0;
    rx_reassembly_.clear();
    rx_chunk_seen_.clear();
    tx_seq_ = 0;
    tx_frame_id_ = 0;
    last_input_tx_ms_ = 0;
    has_last_sent_pad_ = false;
    last_sent_pad_ = libchiaking::controllers::ControllerState{};
    role_.store(CoopRole::None, std::memory_order_release);
    assigned_player_.store(0, std::memory_order_release);
    host_goodbye_.store(false, std::memory_order_release);
    last_host_rx_ms_.store(0, std::memory_order_release);
    codec_known_.store(false, std::memory_order_release);
    rx_packets_.store(0, std::memory_order_release);
}

void NetCoopRelay::setGuestCallbacks(VideoSink on_video, AudioSink on_audio) {
    std::lock_guard lock(codec_mtx_);
    guest_video_cb_ = std::move(on_video);
    guest_audio_cb_ = std::move(on_audio);
}

void NetCoopRelay::setHostKeyframeCallback(KeyframeRequester on_keyframe) {
    host_keyframe_cb_ = std::move(on_keyframe);
}

void NetCoopRelay::cacheParameterSets(const uint8_t* data, size_t size) {
    for (size_t i = 0; i + 4 < size; ++i) {
        if (data[i] == 0x00 && data[i + 1] == 0x00 &&
            ((data[i + 2] == 0x01) || (data[i + 2] == 0x00 && data[i + 3] == 0x01))) {
            size_t hdr_offset = (data[i + 2] == 0x01) ? i + 3 : i + 4;
            uint8_t h264_nal = data[hdr_offset] & 0x1F;
            uint8_t hevc_nal = (data[hdr_offset] >> 1) & 0x3F;
            bool is_param = host_hevc_.load(std::memory_order_acquire)
                ? (hevc_nal == 32 || hevc_nal == 33 || hevc_nal == 34)
                : (h264_nal == 7 || h264_nal == 8);
            if (is_param) {
                std::lock_guard lock(codec_mtx_);
                cached_param_sets_.assign(data, data + std::min<size_t>(size, 512));
                break;
            }
        }
    }
}

void NetCoopRelay::broadcastVideo(std::span<const std::byte> header, std::span<const std::byte> frame) {
    if (role_.load(std::memory_order_acquire) != CoopRole::Host) return;
    if (!header.empty()) {
        cacheParameterSets(reinterpret_cast<const uint8_t*>(header.data()), header.size());
    } else if (!frame.empty()) {
        cacheParameterSets(reinterpret_cast<const uint8_t*>(frame.data()), frame.size());
    }
    if (connectedGuestCount() == 0) return;

    const auto* fdata = reinterpret_cast<const uint8_t*>(frame.data());
    if (header.empty()) {
        bool is_idr = frame.size() > 8192;
        for (size_t i = 0; i + 4 < std::min<size_t>(frame.size(), 64); ++i) {
            if (fdata[i] == 0x00 && fdata[i + 1] == 0x00 &&
                ((fdata[i + 2] == 0x01) || (fdata[i + 2] == 0x00 && fdata[i + 3] == 0x01))) {
                size_t off = (fdata[i + 2] == 0x01) ? i + 3 : i + 4;
                uint8_t h264_nal = fdata[off] & 0x1F;
                uint8_t hevc_nal = (fdata[off] >> 1) & 0x3F;
                if (host_hevc_.load(std::memory_order_acquire)
                        ? (hevc_nal == 19 || hevc_nal == 20)
                        : (h264_nal == 5)) {
                    is_idr = true;
                    break;
                }
            }
        }
        std::lock_guard lock(codec_mtx_);
        if (is_idr && !cached_param_sets_.empty()) {
            tx_video_buf_.resize(cached_param_sets_.size() + frame.size());
            std::memcpy(tx_video_buf_.data(), cached_param_sets_.data(), cached_param_sets_.size());
            std::memcpy(tx_video_buf_.data() + cached_param_sets_.size(), fdata, frame.size());
            sendFragmented(RelayPacketType::VideoChunk, tx_video_buf_.data(), tx_video_buf_.size());
        } else {
            sendFragmented(RelayPacketType::VideoChunk, fdata, frame.size());
        }
        return;
    }

    tx_video_buf_.resize(header.size() + frame.size());
    std::memcpy(tx_video_buf_.data(), header.data(), header.size());
    std::memcpy(tx_video_buf_.data() + header.size(), fdata, frame.size());
    sendFragmented(RelayPacketType::VideoChunk, tx_video_buf_.data(), tx_video_buf_.size());
}

void NetCoopRelay::broadcastAudio(std::span<const std::byte> packet) {
    if (role_.load(std::memory_order_acquire) != CoopRole::Host ||
        connectedGuestCount() == 0 || packet.empty()) {
        return;
    }
    const uint16_t audio_fid = tx_frame_id_;
    sendFragmented(RelayPacketType::AudioFrame,
                   reinterpret_cast<const uint8_t*>(packet.data()), packet.size());
    tx_frame_id_ = audio_fid;
    sendFragmented(RelayPacketType::AudioFrame,
                   reinterpret_cast<const uint8_t*>(packet.data()), packet.size());
}

void NetCoopRelay::sendFragmented(RelayPacketType type, const uint8_t* data, size_t size,
                                  const sockaddr_in* single_target) {
    if (!data || size == 0 || sock_ < 0) return;

    std::array<sockaddr_in, RELAY_MAX_GUESTS> targets{};
    size_t target_count = 0;

    if (single_target) {
        targets[0] = *single_target;
        target_count = 1;
    } else {
        const uint64_t now = nowMs();
        std::lock_guard lock(guests_mtx_);
        pruneStaleGuests(now);
        for (const auto& g : guests_) {
            if (g.active) {
                targets[target_count++] = g.addr;
            }
        }
    }

    if (target_count == 0) return;

    const uint8_t total_chunks = static_cast<uint8_t>((size + RELAY_MAX_PAYLOAD - 1) / RELAY_MAX_PAYLOAD);
    const uint16_t fid = tx_frame_id_++;

    uint8_t packet[sizeof(RelayHeader) + RELAY_MAX_PAYLOAD];
    for (uint8_t idx = 0; idx < total_chunks; ++idx) {
        size_t offset = static_cast<size_t>(idx) * RELAY_MAX_PAYLOAD;
        uint16_t chunk_len = static_cast<uint16_t>(std::min<size_t>(RELAY_MAX_PAYLOAD, size - offset));

        RelayHeader hdr{
            RELAY_MAGIC,
            static_cast<uint8_t>(type),
            tx_seq_++,
            fid,
            idx,
            total_chunks,
            chunk_len,
            static_cast<uint8_t>(host_hevc_.load(std::memory_order_acquire) ? 1 : 0),
            host_w_.load(std::memory_order_acquire),
            host_h_.load(std::memory_order_acquire)
        };

        std::memcpy(packet, &hdr, sizeof(hdr));
        std::memcpy(packet + sizeof(hdr), data + offset, chunk_len);
        for (size_t t = 0; t < target_count; ++t) {
            ::sendto(sock_, packet, sizeof(hdr) + chunk_len, 0,
                     reinterpret_cast<const sockaddr*>(&targets[t]), sizeof(targets[t]));
        }
        if (total_chunks > 8 && ((idx + 1) % 8 == 0) && (idx + 1 < total_chunks)) {
            std::this_thread::sleep_for(std::chrono::microseconds(250));
        }
    }
}

void NetCoopRelay::sendGuestInput(const libchiaking::controllers::ControllerState& pad) {
    if (role_.load(std::memory_order_acquire) != CoopRole::Guest || sock_ < 0) return;

    libchiaking::controllers::ControllerState clean = pad;
    auto snap = [](int16_t v) -> int16_t { return (v > -400 && v < 400) ? 0 : v; };
    clean.left_x = snap(clean.left_x);
    clean.left_y = snap(clean.left_y);
    clean.right_x = snap(clean.right_x);
    clean.right_y = snap(clean.right_y);

    const WirePadState wire = packPad(clean);
    const WirePadState prev_wire = packPad(last_sent_pad_);
    const uint64_t now = nowMs();
    const bool changed = !has_last_sent_pad_ ||
        std::memcmp(&wire, &prev_wire, sizeof(WirePadState)) != 0;
    if (!changed && (now - last_input_tx_ms_) < 50) {
        return;
    }

    last_sent_pad_ = clean;
    has_last_sent_pad_ = true;
    last_input_tx_ms_ = now;

    uint8_t packet[sizeof(RelayHeader) + sizeof(WirePadState)];
    RelayHeader hdr{
        RELAY_MAGIC,
        static_cast<uint8_t>(RelayPacketType::GuestInput),
        tx_seq_++,
        0, 0, 1,
        sizeof(WirePadState)
    };

    std::memcpy(packet, &hdr, sizeof(hdr));
    std::memcpy(packet + sizeof(hdr), &wire, sizeof(WirePadState));
    ::sendto(sock_, packet, sizeof(packet), 0,
             reinterpret_cast<sockaddr*>(&peer_addr_), sizeof(peer_addr_));
}

void NetCoopRelay::mergeInto(libchiaking::controllers::ControllerState& dst,
                           const libchiaking::controllers::ControllerState& src) {
    libchiaking::controllers::ControllerInput d(dst);
    libchiaking::controllers::ControllerInput s(src);
    dst = d.merged(s).state();
}

void NetCoopRelay::routeHostInputs(std::array<libchiaking::controllers::ControllerState, 4>& seats,
                                   std::array<bool, 4>& has_remote_seat) {
    has_remote_seat = {false, false, false, false};
    if (role_.load(std::memory_order_acquire) != CoopRole::Host) {
        return;
    }

    const uint64_t now = nowMs();
    const bool separate = (mode_.load(std::memory_order_acquire) == CoopInputMode::SeparateP2Slot);

    std::lock_guard lock(guests_mtx_);
    pruneStaleGuests(now);
    for (size_t i = 0; i < RELAY_MAX_GUESTS; ++i) {
        if (!guests_[i].active) continue;
        if (separate) {
            seats[i + 1] = guests_[i].state;
            has_remote_seat[i + 1] = true;
        } else {
            mergeInto(seats[0], guests_[i].state);
        }
    }
}

void NetCoopRelay::rxLoop() {
    uint8_t buf[2048];
    sockaddr_in src{};
    socklen_t src_len = sizeof(src);

    uint64_t last_hello_ms = nowMs();
    while (running_.load(std::memory_order_acquire)) {
        if (role_.load(std::memory_order_acquire) == CoopRole::Guest &&
            !codec_known_.load(std::memory_order_acquire)) {
            const uint64_t now = nowMs();
            if (now - last_hello_ms >= 400) {
                last_hello_ms = now;
                RelayHeader hello{RELAY_MAGIC, static_cast<uint8_t>(RelayPacketType::Hello), tx_seq_++, 0, 0, 1, 0};
                ::sendto(sock_, &hello, sizeof(hello), 0,
                         reinterpret_cast<const sockaddr*>(&peer_addr_), sizeof(peer_addr_));
            }
        }
        ssize_t n = ::recvfrom(sock_, buf, sizeof(buf), 0,
                               reinterpret_cast<sockaddr*>(&src), &src_len);
        if (n < static_cast<ssize_t>(sizeof(RelayHeader))) continue;

        RelayHeader hdr{};
        std::memcpy(&hdr, buf, sizeof(hdr));
        if (hdr.magic != RELAY_MAGIC) continue;
        if (sizeof(RelayHeader) + hdr.payload_len > static_cast<size_t>(n)) continue;

        const auto* payload = reinterpret_cast<const std::byte*>(buf + sizeof(RelayHeader));
        auto pkt_type = static_cast<RelayPacketType>(hdr.type);

        if (role_.load(std::memory_order_acquire) == CoopRole::Host) {
            const uint64_t now = nowMs();
            const bool separate = (mode_.load(std::memory_order_acquire) == CoopInputMode::SeparateP2Slot);

            if (pkt_type == RelayPacketType::Hello || pkt_type == RelayPacketType::KeyframeReq) {
                int slot_idx = -1;
                {
                    std::lock_guard lock(guests_mtx_);
                    slot_idx = findOrAssignGuestSlot(src, now, true);
                }
                if (slot_idx < 0) continue;

                const uint8_t player_num = separate ? static_cast<uint8_t>(slot_idx + 2) : 0;
                sendWelcomeTo(src, player_num);

                {
                    std::lock_guard lock(codec_mtx_);
                    if (!cached_param_sets_.empty()) {
                        sendFragmented(RelayPacketType::VideoChunk,
                                       cached_param_sets_.data(),
                                       cached_param_sets_.size(),
                                       &src);
                    }
                }
                if (host_keyframe_cb_) host_keyframe_cb_();
            } else if (pkt_type == RelayPacketType::GuestInput &&
                       hdr.payload_len == sizeof(WirePadState)) {
                WirePadState wire{};
                std::memcpy(&wire, payload, sizeof(WirePadState));
                int slot_idx = -1;
                {
                    std::lock_guard lock(guests_mtx_);
                    slot_idx = findOrAssignGuestSlot(src, now, true);
                    if (slot_idx >= 0) {
                        auto& g = guests_[slot_idx];
                        if (!g.has_input_seq || static_cast<int16_t>(hdr.seq - g.last_input_seq) > 0) {
                            g.last_input_seq = hdr.seq;
                            g.has_input_seq = true;
                            g.state = unpackPad(wire);
                        }
                    }
                }
                if (slot_idx >= 0 && (hdr.seq % 60 == 0)) {
                    const uint8_t player_num = separate ? static_cast<uint8_t>(slot_idx + 2) : 0;
                    sendWelcomeTo(src, player_num);
                }
            }
        } else if (role_.load(std::memory_order_acquire) == CoopRole::Guest) {
            last_host_rx_ms_.store(nowMs(), std::memory_order_release);
            if (pkt_type == RelayPacketType::Goodbye) {
                host_goodbye_.store(true, std::memory_order_release);
                continue;
            }
            if (pkt_type == RelayPacketType::Welcome) {
                assigned_player_.store((hdr.flags >> 1) & 0x07, std::memory_order_release);
                continue;
            }

            VideoSink vcb;
            AudioSink acb;
            {
                std::lock_guard lock(codec_mtx_);
                vcb = guest_video_cb_;
                acb = guest_audio_cb_;
            }
            if (pkt_type == RelayPacketType::AudioFrame && acb) {
                if (hdr.frame_id != rx_last_audio_id_) {
                    rx_last_audio_id_ = hdr.frame_id;
                    acb(std::span(payload, hdr.payload_len));
                }
            } else if (pkt_type == RelayPacketType::VideoChunk) {
                host_hevc_.store((hdr.flags & 0x01) != 0, std::memory_order_release);
                if (hdr.width > 0 && hdr.height > 0) {
                    uint16_t prev_w = host_w_.exchange(hdr.width, std::memory_order_acq_rel);
                    uint16_t prev_h = host_h_.exchange(hdr.height, std::memory_order_acq_rel);
                    if (codec_known_.load(std::memory_order_acquire) && (prev_w != hdr.width || prev_h != hdr.height)) {
                        res_changed_.store(true, std::memory_order_release);
                    }
                }
                codec_known_.store(true, std::memory_order_release);
                if (!vcb) continue;
                rx_packets_.fetch_add(1, std::memory_order_relaxed);
                if (hdr.chunk_total == 1) {
                    vcb(std::span(payload, hdr.payload_len));
                } else if (hdr.chunk_idx < hdr.chunk_total) {
                    if (hdr.frame_id != rx_frame_id_) {
                        rx_frame_id_ = hdr.frame_id;
                        rx_chunks_received_ = 0;
                        rx_actual_size_ = static_cast<size_t>(hdr.chunk_total) * RELAY_MAX_PAYLOAD;
                        rx_reassembly_.assign(rx_actual_size_, std::byte{0});
                        rx_chunk_seen_.assign(hdr.chunk_total, 0);
                    }
                    if (hdr.chunk_idx < rx_chunk_seen_.size() && !rx_chunk_seen_[hdr.chunk_idx]) {
                        size_t off = static_cast<size_t>(hdr.chunk_idx) * RELAY_MAX_PAYLOAD;
                        if (off + hdr.payload_len <= rx_reassembly_.size()) {
                            std::memcpy(rx_reassembly_.data() + off, payload, hdr.payload_len);
                            rx_chunk_seen_[hdr.chunk_idx] = 1;
                            rx_chunks_received_++;
                            if (hdr.chunk_idx + 1 == hdr.chunk_total) {
                                rx_actual_size_ = off + hdr.payload_len;
                            }
                        }
                    }
                    if (rx_chunks_received_ == hdr.chunk_total && rx_actual_size_ <= rx_reassembly_.size()) {
                        vcb(std::span(rx_reassembly_.data(), rx_actual_size_));
                        rx_chunks_received_ = 0;
                        rx_actual_size_ = 0;
                        rx_chunk_seen_.clear();
                    }
                }
            }
        }
    }
}

} // namespace akira::play
