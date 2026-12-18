#ifndef AKIRA_IO_HAPTIC_MANAGER_HPP
#define AKIRA_IO_HAPTIC_MANAGER_HPP

#include <cstdint>
#include <chrono>
#include <atomic>
#include <mutex>

#include "play/ds5_intensity.hpp"
#include "play/rumble_profile.hpp"
#include <memory>
#include <span>

#include "platform/haptics/provider.hpp"

namespace akira::settings {
class DeveloperSettings;
}

namespace akira::play {

class InputManager;

class HapticManager
{
public:
    HapticManager(std::unique_ptr<akira::platform::HapticsProvider> pad, const settings::DeveloperSettings& developer);
    ~HapticManager();

    // Disable copy
    HapticManager(const HapticManager&) = delete;
    HapticManager& operator=(const HapticManager&) = delete;


    void setRumble(uint8_t left, uint8_t right);
    void processHapticAudio(std::span<const std::byte> pcm);
    void releaseWhenIdle();
    void mute(bool muted);

    void setInputManager(InputManager* input) { m_input = input; }

    void setConsoleVibration(uint8_t wire)
    {
        m_console_vibration.store(wire, std::memory_order_relaxed);
    }

    bool isLocked() const { return m_haptic_lock.load(std::memory_order_acquire); }

    RumbleProfile profile() const;
    void apply(const RumbleProfile& profile);
    float consoleVibrationScale() const;
    void emitHaptic(float left, float right);

private:
    void setHapticRumble(uint8_t left, uint8_t right);

    void emitMotorsLegacy(const uint8_t* buf, size_t buf_size);

    RumbleProfile m_profile;
    int m_haptic_base = HapticBaseForIntensity(m_profile.haptic_intensity);

    void emit(float left, float right);

    InputManager* m_input = nullptr;
    std::unique_ptr<akira::platform::HapticsProvider> m_pad;
    const settings::DeveloperSettings& m_developer;

    std::atomic<uint8_t> m_console_vibration{
        (uint8_t)Ds5EffectIntensity::Strong};
    float m_envelope = 0.0f;
    mutable std::mutex m_mutex;
    std::atomic<bool> m_muted{false};

    std::uint32_t m_rumble_events = 0;
    std::uint32_t m_haptic_buffers = 0;
    std::uint32_t m_stream_logged = 0;

    RumbleSource effectiveSource() const;
    float rumbleStrength() const;




    std::atomic<bool> m_haptic_lock{false};
    std::chrono::steady_clock::time_point m_last_haptic;

    static constexpr auto idle_release = std::chrono::milliseconds(30);
    static constexpr float envelope_floor = 0.01f;
};

}

#endif // AKIRA_IO_HAPTIC_MANAGER_HPP
