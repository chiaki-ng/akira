#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>
#include <switch.h>

#include <libchiaking/play_types.hpp>

#include "app/ui_window.hpp"
#include "play/controller_settings.hpp"
#include "play/gesture_timing.hpp"
#include "play/swipe_direction.hpp"
#include "play/touch_claim.hpp"
#include "play/touch_id.hpp"
#include "play/touchpad_click.hpp"
#include "platform/pads/pad.hpp"

namespace akira::play {

class Session;

class TouchTracker {
public:
    static constexpr std::array<std::uint32_t, 4> swipeButtons{
        SWIPE_TOUCHPAD_UP, SWIPE_TOUCHPAD_DOWN,
        SWIPE_TOUCHPAD_LEFT, SWIPE_TOUCHPAD_RIGHT
    };

    TouchTracker(Session& session, const ControllerSettings& controllers, app::UiWindow& window);

    void setTargetPS5(bool ps5) { m_is_ps5 = ps5; }
    void update(libchiaking::controllers::ControllerInput& input, const akira::platform::Pad& pad, u64 buttons,
        gesture::TimePoint now);
    void forgetFingers() { m_finger_touch_ids.clear(); }
    void dropOverlayDrag() { m_overlay_drag_finger.reset(); }
    auto swiping(std::size_t direction) const -> bool { return m_swipes[direction].touchId.has_value(); }

private:
    static constexpr std::uint32_t touchscreenMaxX = 1280;
    static constexpr std::uint32_t touchscreenMaxY = 720;
    static constexpr std::uint32_t borderWidth = 64;
    static constexpr std::array<const char*, 4> swipeNames{ "UP", "DOWN", "LEFT", "RIGHT" };

    struct Contact {
        std::uint32_t finger;
        std::uint32_t rawX;
        std::uint32_t rawY;
        std::uint16_t x;
        std::uint16_t y;
    };

    struct PendingBorderTap {
        uint16_t down_x;
        uint16_t down_y;
        gesture::TimePoint downAt;
        static constexpr int TAP_MAX_MOVE = 80;
    };

    struct SwipePath {
        int16_t startX;
        int16_t startY;
        int16_t endX;
        int16_t endY;
    };

    struct SyntheticSwipe {
        std::optional<TouchId> touchId;
        SwipePath path{};
        gesture::TimePoint startedAt{};
        bool buttonWasPressed = false;
    };

    struct Sticks {
        HidAnalogStickState left;
        HidAnalogStickState right;
    };

    static auto startTouch(libchiaking::controllers::ControllerInput& input, uint16_t x, uint16_t y) noexcept
        -> std::optional<TouchId>;
    static auto fingers(const HidTouchScreenState& screen) -> std::span<const HidTouchState>;
    static auto isDown(const HidTouchScreenState& screen, std::uint32_t finger) -> bool;
    static auto isBorder(const Contact& contact) -> bool;
    static auto movedBeyondTap(const PendingBorderTap& tap, const Contact& contact) -> bool;
    static auto touchFraction(uint32_t rawX, uint32_t rawY) -> TouchClaim::Fraction;
    static auto stickDirectionValid(const std::vector<uint64_t>& combo, const Sticks& sticks) -> bool;

    void readTouchScreen(libchiaking::controllers::ControllerInput& input, gesture::TimePoint now);
    void warnTouchesKeptOnEmptyRead(gesture::TimePoint now);
    void focusOneFinger(HidTouchScreenState& screen) const;
    void logTouchTransition(const HidTouchScreenState& screen);
    void liftMissingFingers(libchiaking::controllers::ControllerInput& input, const HidTouchScreenState& screen);
    void dropLiftedBorderTaps(const HidTouchScreenState& screen);
    void releaseLiftedOverlay(const HidTouchScreenState& screen);
    auto contact(const HidTouchState& touch) const -> Contact;
    void trackContact(libchiaking::controllers::ControllerInput& input, const Contact& contact, gesture::TimePoint now);
    void beginContact(libchiaking::controllers::ControllerInput& input, const Contact& contact, gesture::TimePoint now);
    void advanceBorderTap(libchiaking::controllers::ControllerInput& input,
        std::map<uint32_t, PendingBorderTap>::iterator pending, const Contact& contact, gesture::TimePoint now);
    void commitBorderSwipe(libchiaking::controllers::ControllerInput& input, const Contact& contact);
    void commitBorderTap(libchiaking::controllers::ControllerInput& input, const Contact& contact,
        gesture::TimePoint now);
    void moveContact(libchiaking::controllers::ControllerInput& input, std::optional<TouchId> touch,
        const Contact& contact);
    auto pressContact(libchiaking::controllers::ControllerInput& input, const Contact& contact)
        -> std::optional<TouchId>;

    bool grabOverlay(uint32_t rawX, uint32_t rawY);
    void dragOverlay(uint32_t rawX, uint32_t rawY);
    void releaseOverlay();
    float screenScaleX() const;
    float screenScaleY() const;

    void updateSyntheticSwipes(libchiaking::controllers::ControllerInput& input, const akira::platform::Pad& pad,
        u64 buttons, gesture::TimePoint now);
    void updateSwipe(libchiaking::controllers::ControllerInput& input, std::size_t direction,
        const ButtonMapping& mapping, u64 buttons, const Sticks& sticks, gesture::TimePoint now);
    void cancelSwipe(libchiaking::controllers::ControllerInput& input, std::size_t direction);
    void beginSwipe(libchiaking::controllers::ControllerInput& input, std::size_t direction, bool pressed,
        gesture::TimePoint now);
    void advanceSwipe(libchiaking::controllers::ControllerInput& input, std::size_t direction, bool pressed,
        gesture::TimePoint now);
    auto swipePath(std::size_t direction) const -> SwipePath;

    Session& m_session;
    const ControllerSettings& m_controllers;
    app::UiWindow& m_window;

    bool m_is_ps5 = false;
    std::map<uint32_t, std::optional<TouchId>> m_finger_touch_ids;
    std::map<uint32_t, PendingBorderTap> m_pending_border_taps;
    std::optional<uint32_t> m_overlay_drag_finger;
    std::array<SyntheticSwipe, 4> m_swipes{};
    TouchpadClick m_click;
    int m_prev_touch_count = 0;
    gesture::TimePoint m_next_touch_warning{};
};

}
