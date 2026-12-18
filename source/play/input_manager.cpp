#include "play/input_manager.hpp"
#include "play/sample_cadence.hpp"
#include "play/controller_settings.hpp"
#include "play/remap_target.hpp"
#include "play/switch_button.hpp"
#include <cmath>
#include <cstring>
#include <algorithm>
#include <array>
#include <utility>
#include "log/log.hpp"

namespace akira::play {

static_assert(bits(SwitchButton::A) == HidNpadButton_A && bits(SwitchButton::B) == HidNpadButton_B);
static_assert(bits(SwitchButton::StickL) == HidNpadButton_StickL && bits(SwitchButton::Minus) == HidNpadButton_Minus);
static_assert(bits(SwitchButton::Left) == HidNpadButton_Left && bits(SwitchButton::Down) == HidNpadButton_Down);
static_assert(bits(SwitchButton::StickLLeft) == HidNpadButton_StickLLeft && bits(SwitchButton::StickRDown) == HidNpadButton_StickRDown);
static_assert(bits(SwitchButton::LeftSL) == HidNpadButton_LeftSL && bits(SwitchButton::RightSR) == HidNpadButton_RightSR);

InputManager::InputManager(Session& session, akira::platform::PadProvider& pads, const ControllerSettings& controllers,
                           app::UiWindow& window)
    : m_pads(pads)
    , m_controllers(controllers)
    , m_state_mutex(m_pads.mutex())
    , m_touch(session, controllers, window)
{
}

InputManager::~InputManager()
{
    cleanup();
}

std::uint32_t InputManager::button(libchiaking::controllers::ControllerButton held) noexcept
{
    return static_cast<std::uint32_t>(held);
}

auto InputManager::comboHeld(const std::vector<uint64_t>& combo, u64 buttons) -> bool
{
    return std::ranges::all_of(combo, [buttons](uint64_t hidBtn) { return (buttons & hidBtn) != 0; });
}

void InputManager::setTargetPS5(bool ps5)
{
    std::lock_guard<std::mutex> lock(m_state_mutex);
    m_touch.setTargetPS5(ps5);
}

bool InputManager::init()
{
    std::lock_guard<std::mutex> lock(m_state_mutex);

    bool vibration_permitted = true;
    if (R_SUCCEEDED(hidIsVibrationPermitted(&vibration_permitted)) && !vibration_permitted) {
        log::warning("Controller Vibration is off in System Settings - "
                              "nothing sent through HOS will be felt");
    }

    padConfigureInput(8, HidNpadStyleSet_NpadStandard);
    hidInitializeTouchScreen();

    m_pads.open();

    return true;
}

void InputManager::cleanup()
{
    std::lock_guard<std::mutex> lock(m_state_mutex);
    m_menu_held.store(false, std::memory_order_release);

    m_pads.close();
    m_touch.dropOverlayDrag();
    m_rumble_pending.reset();
    m_rumble_sent.reset();
}


void InputManager::sendRumble(float left, float right, float freqLow, float freqHigh,
    float nonNativeScale)
{
    std::lock_guard<std::mutex> lock(m_state_mutex);
    akira::platform::Pad* pad = m_pads.current();
    if (!pad)
        return;
    if (!pad->nativeRumble()) {
        left *= nonNativeScale;
        right *= nonNativeScale;
    }
    m_rumble_pending = RumbleWave{ left, right, freqLow, freqHigh };
}

void InputManager::flushRumble(akira::platform::Pad& pad)
{
    if (!m_rumble_pending)
        return;
    const RumbleWave wave = *std::exchange(m_rumble_pending, std::nullopt);
    if (m_rumble_sent == wave)
        return;
    m_rumble_sent = wave;
    pad.sendRumble(wave.left, wave.right, wave.freqLow, wave.freqHigh);
}


void InputManager::applyPadInput(akira::platform::Pad& pad, libchiaking::controllers::ControllerState& state)
{
    state.buttons = 0;
    state.l2 = 0x00;
    state.r2 = 0x00;

    u64 consumedButtons = 0;
    if (pad.usesButtonMapping())
        consumedButtons = applyMappedButtons(pad, state);
    else
        applyNativeButtons(pad, state);

    applySticks(pad, state, consumedButtons);
}

void InputManager::applyNativeButtons(akira::platform::Pad& pad, libchiaking::controllers::ControllerState& state) const
{
    pad.readButtons(state);
    pad.readTriggers(state);
    if (m_swallowed != 0)
        state.buttons &= ~button(libchiaking::controllers::ControllerButton::r3);
}

auto InputManager::applyMappedButtons(akira::platform::Pad& pad, libchiaking::controllers::ControllerState& state) const
    -> u64
{
    const u64 buttons = pad.heldButtons() & ~m_swallowed;
    const std::shared_ptr<const play::ButtonMapping> mapping = m_controllers.buttonMapping();
    const u64 consumedButtons = consumedByCombos(*mapping, buttons) | consumedBySwipes(*mapping);

    applyDpad(state, buttons & ~consumedButtons);
    applyMapping(*mapping, state, buttons, consumedButtons);
    pad.readTriggers(state);
    return consumedButtons;
}

auto InputManager::consumedByCombos(const ButtonMapping& mapping, u64 buttons) const -> u64
{
    u64 consumedButtons = 0;
    for (const auto& [target, combo] : mapping) {
        if (combo.size() <= 1) continue;
        if (!m_controllers.isButtonEnabled(target))
            continue;
        if (comboHeld(combo, buttons)) {
            for (uint64_t hidBtn : combo)
                consumedButtons |= hidBtn;
        }
    }
    return consumedButtons;
}

auto InputManager::consumedBySwipes(const ButtonMapping& mapping) const -> u64
{
    u64 consumedButtons = 0;
    for (std::size_t i = 0; i < TouchTracker::swipeButtons.size(); i++) {
        if (!m_controllers.isButtonEnabled(TouchTracker::swipeButtons[i]))
            continue;
        if (m_touch.swiping(i)) {
            auto it = mapping.find(TouchTracker::swipeButtons[i]);
            if (it != mapping.end()) {
                for (uint64_t hidBtn : it->second)
                    consumedButtons |= hidBtn;
            }
        }
    }
    return consumedButtons;
}

void InputManager::applyDpad(libchiaking::controllers::ControllerState& state, u64 dpadButtons)
{
    if (dpadButtons & HidNpadButton_Left)  state.buttons |= button(libchiaking::controllers::ControllerButton::dpad_left);
    if (dpadButtons & HidNpadButton_Right) state.buttons |= button(libchiaking::controllers::ControllerButton::dpad_right);
    if (dpadButtons & HidNpadButton_Up)    state.buttons |= button(libchiaking::controllers::ControllerButton::dpad_up);
    if (dpadButtons & HidNpadButton_Down)  state.buttons |= button(libchiaking::controllers::ControllerButton::dpad_down);
}

void InputManager::applyMapping(const ButtonMapping& mapping, libchiaking::controllers::ControllerState& state,
    u64 buttons, u64 consumedButtons) const
{
    for (const auto& [target, combo] : mapping) {
        if (combo.empty()) continue;
        if (!m_controllers.isButtonEnabled(target))
            continue;

        if (combo.size() == 1 && (consumedButtons & combo[0]))
            continue;

        if (!comboHeld(combo, buttons))
            continue;

        switch (target) {
            case RemapTarget::L2: state.l2 = 0xff; break;
            case RemapTarget::R2: state.r2 = 0xff; break;
            case RemapTarget::SwipeUp:
            case RemapTarget::SwipeDown:
            case RemapTarget::SwipeLeft:
            case RemapTarget::SwipeRight: break;
            default: state.buttons |= remapKey(target);
        }
    }
}

void InputManager::applySticks(const akira::platform::Pad& pad, libchiaking::controllers::ControllerState& state,
    u64 consumedButtons)
{
    HidAnalogStickState left = pad.stickPos(0);
    HidAnalogStickState right = pad.stickPos(1);

    static constexpr u64 leftStickDirs = HidNpadButton_StickLUp | HidNpadButton_StickLDown
                                       | HidNpadButton_StickLLeft | HidNpadButton_StickLRight;
    static constexpr u64 rightStickDirs = HidNpadButton_StickRUp | HidNpadButton_StickRDown
                                        | HidNpadButton_StickRLeft | HidNpadButton_StickRRight;

    if (consumedButtons & leftStickDirs) {
        state.left_x = 0;
        state.left_y = 0;
    } else {
        state.left_x = left.x;
        state.left_y = -left.y;
    }

    if (consumedButtons & rightStickDirs) {
        state.right_x = 0;
        state.right_y = 0;
    } else {
        state.right_x = right.x;
        state.right_y = -right.y;
    }
}


void InputManager::update(libchiaking::controllers::ControllerInput& input)
{
    akira::platform::PadProvider::Callbacks callbacks;
    std::unique_lock<std::mutex> lock(m_state_mutex);

    akira::platform::Pad* pad = m_pads.acquire(callbacks);
    if (!pad)
    {
        input.set_idle();
        lock.unlock();
        for (auto& callback : callbacks)
            callback();
        return;
    }

    const auto now = gesture::Clock::now();

    pad->poll();
    flushRumble(*pad);
    m_menu_held.store(pad->menuHeld(), std::memory_order_release);

    m_chord.update(m_screenshot_chord.load(std::memory_order_acquire) ? pad->heldButtons() : 0);
    m_swallowed = m_chord.swallowing() ? play::ScreenshotChord::stick : 0;
    applyPadInput(*pad, input.state());
    m_swallowed = 0;

    u64 buttons = pad->usesButtonMapping() ? pad->heldButtons() : 0;

    if (!pad->readTouchpad(input))
        m_touch.update(input, *pad, buttons, now);

    if (m_motion_cadence.due(now))
        readSixAxis(input.state());

    lock.unlock();
    for (auto& callback : callbacks)
        callback();
}

void InputManager::forgetTouches()
{
    std::lock_guard<std::mutex> lock(m_state_mutex);
    m_touch.forget();
}

bool InputManager::readSixAxis(libchiaking::controllers::ControllerState& state)
{
    akira::platform::Pad* pad = m_pads.current();
    if (!pad)
        return false;
    auto reading = pad->readGyro();
    if (!reading)
        return false;
    HidSixAxisSensorState& sixaxis = *reading;

    state.gyro_x = sixaxis.angular_velocity.x * 2.0f * M_PI;
    state.gyro_y = sixaxis.angular_velocity.z * 2.0f * M_PI;
    state.gyro_z = -sixaxis.angular_velocity.y * 2.0f * M_PI;

    m_raw_accel_x = -sixaxis.acceleration.x;
    m_raw_accel_y = -sixaxis.acceleration.z;
    m_raw_accel_z = sixaxis.acceleration.y;

    state.accel_x = m_raw_accel_x - m_accel_zero_x;
    state.accel_y = m_raw_accel_y - m_accel_zero_y;
    state.accel_z = m_raw_accel_z - m_accel_zero_z;

    // Convert rotation matrix to quaternion
    float (*dm)[3] = sixaxis.direction.direction;
    float m[3][3] = {
        {dm[0][0], dm[2][0], dm[1][0]},
        {dm[0][2], dm[2][2], dm[1][2]},
        {dm[0][1], dm[2][1], dm[1][1]}
    };
    std::array<float, 4> q;
    float t;
    if (m[2][2] < 0)
    {
        if (m[0][0] > m[1][1])
        {
            t = 1 + m[0][0] - m[1][1] - m[2][2];
            q = {t, m[0][1] + m[1][0], m[2][0] + m[0][2], m[1][2] - m[2][1]};
        }
        else
        {
            t = 1 - m[0][0] + m[1][1] - m[2][2];
            q = {m[0][1] + m[1][0], t, m[1][2] + m[2][1], m[2][0] - m[0][2]};
        }
    }
    else
    {
        if (m[0][0] < -m[1][1])
        {
            t = 1 - m[0][0] - m[1][1] + m[2][2];
            q = {m[2][0] + m[0][2], m[1][2] + m[2][1], t, m[0][1] - m[1][0]};
        }
        else
        {
            t = 1 + m[0][0] + m[1][1] + m[2][2];
            q = {m[1][2] - m[2][1], m[2][0] - m[0][2], m[0][1] - m[1][0], t};
        }
    }
    float fac = 0.5f / sqrt(t);
    state.orient_x = q[0] * fac;
    state.orient_y = q[1] * fac;
    state.orient_z = -q[2] * fac;
    state.orient_w = q[3] * fac;
    return true;
}

void InputManager::resetMotionControls()
{
    std::lock_guard<std::mutex> lock(m_state_mutex);

    akira::platform::Pad* pad = m_pads.current();
    if (!pad)
        return;

    m_accel_zero_x = m_raw_accel_x;
    m_accel_zero_y = m_raw_accel_y - 1.0f;
    m_accel_zero_z = m_raw_accel_z;

    pad->resetMotion();

    log::info("Motion controls reset: zero offset = ({}, {}, {})",
        m_accel_zero_x, m_accel_zero_y, m_accel_zero_z);
}

}
