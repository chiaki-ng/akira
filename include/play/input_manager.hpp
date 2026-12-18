#ifndef AKIRA_IO_INPUT_MANAGER_HPP
#define AKIRA_IO_INPUT_MANAGER_HPP

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <switch.h>

#include "app/ui_window.hpp"
#include "play/gesture_timing.hpp"
#include "platform/pads/pad.hpp"
#include "play/sample_cadence.hpp"
#include "play/screenshot_chord.hpp"
#include "play/touch_tracker.hpp"
#include "platform/pads/provider.hpp"

#include <libchiaking/play_types.hpp>

namespace akira::play {

class ControllerSettings;
class Session;

class InputManager
{
public:
    InputManager(Session& session, akira::platform::PadProvider& pads, const ControllerSettings& controllers,
                 app::UiWindow& window);
    ~InputManager();

    InputManager(const InputManager&) = delete;
    InputManager& operator=(const InputManager&) = delete;

    void setTargetPS5(bool ps5);

    bool init();
    void cleanup();
    void update(libchiaking::controllers::ControllerInput& input);
    void forgetTouches();

    void sendRumble(float left, float right, float freqLow, float freqHigh,
        float nonNativeScale = 1.0f);
    bool menuHeld() const { return m_menu_held.load(std::memory_order_acquire); }
    void setScreenshotChord(bool enabled) { m_screenshot_chord.store(enabled, std::memory_order_release); }

    void applyPadInput(akira::platform::Pad& pad, libchiaking::controllers::ControllerState& state);

private:
    struct RumbleWave {
        float left = 0.0f;
        float right = 0.0f;
        float freqLow = 0.0f;
        float freqHigh = 0.0f;

        bool operator==(const RumbleWave&) const = default;
    };

    static std::uint32_t button(libchiaking::controllers::ControllerButton held) noexcept;
    static auto comboHeld(const std::vector<uint64_t>& combo, u64 buttons) -> bool;
    void flushRumble(akira::platform::Pad& pad);
    void applyNativeButtons(akira::platform::Pad& pad, libchiaking::controllers::ControllerState& state) const;
    auto applyMappedButtons(akira::platform::Pad& pad, libchiaking::controllers::ControllerState& state) const -> u64;
    auto consumedByCombos(const ButtonMapping& mapping, u64 buttons) const -> u64;
    auto consumedBySwipes(const ButtonMapping& mapping) const -> u64;
    static void applyDpad(libchiaking::controllers::ControllerState& state, u64 dpadButtons);
    void applyMapping(const ButtonMapping& mapping, libchiaking::controllers::ControllerState& state, u64 buttons,
        u64 consumedButtons) const;
    static void applySticks(const akira::platform::Pad& pad, libchiaking::controllers::ControllerState& state,
        u64 consumedButtons);
    bool readSixAxis(libchiaking::controllers::ControllerState& state);

    akira::platform::PadProvider& m_pads;
    const ControllerSettings& m_controllers;
    std::mutex& m_state_mutex;
    std::atomic<bool> m_menu_held{false};
    std::atomic<bool> m_screenshot_chord{false};
    play::ScreenshotChord m_chord;
    u64 m_swallowed = 0;
    std::optional<RumbleWave> m_rumble_pending;
    std::optional<RumbleWave> m_rumble_sent;

    TouchTracker m_touch;
    SampleCadence m_motion_cadence{MotionPollPeriod};

    // Accelerometer zero offset for gyro reset
    float m_accel_zero_x = 0.0f;
    float m_accel_zero_y = 0.0f;
    float m_accel_zero_z = 0.0f;

    // Current raw accel values (before offset applied)
    float m_raw_accel_x = 0.0f;
    float m_raw_accel_y = 0.0f;
    float m_raw_accel_z = 0.0f;

public:
    void resetMotionControls();
};

}

#endif // AKIRA_IO_INPUT_MANAGER_HPP
