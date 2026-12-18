#include "play/touch_tracker.hpp"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <span>

#include "log/log.hpp"
#include "platform/video/renderer.hpp"
#include "play/session.hpp"

namespace akira::play {

TouchTracker::TouchTracker(Session& session, const ControllerSettings& controllers, app::UiWindow& window)
    : m_session(session)
    , m_controllers(controllers)
    , m_window(window)
{
}

void TouchTracker::update(libchiaking::controllers::ControllerInput& input, const akira::platform::Pad& pad,
    u64 buttons, gesture::TimePoint now)
{
    readTouchScreen(input, now);
    updateSyntheticSwipes(input, pad, buttons, now);
    m_click.update(input, now);
}

auto TouchTracker::startTouch(libchiaking::controllers::ControllerInput& input, uint16_t x, uint16_t y) noexcept
    -> std::optional<TouchId>
{
    const auto started = input.start_touch(x, y);
    return started ? std::optional<TouchId>(TouchId(*started)) : std::nullopt;
}

auto TouchTracker::fingers(const HidTouchScreenState& screen) -> std::span<const HidTouchState>
{
    return std::span<const HidTouchState>(screen.touches)
        .first(static_cast<std::size_t>(std::max<s32>(screen.count, 0)));
}

auto TouchTracker::isDown(const HidTouchScreenState& screen, std::uint32_t finger) -> bool
{
    return std::ranges::any_of(fingers(screen),
        [finger](const HidTouchState& touch) { return touch.finger_id == finger; });
}

auto TouchTracker::isBorder(const Contact& contact) -> bool
{
    return contact.rawX <= borderWidth || contact.rawX >= (touchscreenMaxX - borderWidth) ||
           contact.rawY <= borderWidth || contact.rawY >= (touchscreenMaxY - borderWidth);
}

auto TouchTracker::movedBeyondTap(const PendingBorderTap& tap, const Contact& contact) -> bool
{
    const int dx = static_cast<int>(contact.rawX) - static_cast<int>(tap.down_x);
    const int dy = static_cast<int>(contact.rawY) - static_cast<int>(tap.down_y);
    return dx * dx + dy * dy > PendingBorderTap::TAP_MAX_MOVE * PendingBorderTap::TAP_MAX_MOVE;
}

auto TouchTracker::touchFraction(uint32_t rawX, uint32_t rawY) -> TouchClaim::Fraction
{
    return TouchClaim::Fraction{ .x = static_cast<float>(rawX) / static_cast<float>(touchscreenMaxX),
        .y = static_cast<float>(rawY) / static_cast<float>(touchscreenMaxY) };
}

void TouchTracker::readTouchScreen(libchiaking::controllers::ControllerInput& input, gesture::TimePoint now)
{
    HidTouchScreenState screen = {0};
    if (hidGetTouchScreenStates(&screen, 1) == 0)
    {
        warnTouchesKeptOnEmptyRead(now);
        return;
    }

    focusOneFinger(screen);
    logTouchTransition(screen);
    liftMissingFingers(input, screen);
    dropLiftedBorderTaps(screen);
    releaseLiftedOverlay(screen);

    for (const HidTouchState& touch : fingers(screen))
        trackContact(input, contact(touch), now);
}

void TouchTracker::warnTouchesKeptOnEmptyRead(gesture::TimePoint now)
{
    if (m_finger_touch_ids.empty() || now < m_next_touch_warning)
        return;
    log::warning("Touch: hidGetTouchScreenStates returned 0, preserving {} active touches", m_finger_touch_ids.size());
    m_next_touch_warning = now + gesture::TouchWarningInterval;
}

void TouchTracker::focusOneFinger(HidTouchScreenState& screen) const
{
    if (screen.count <= 1)
        return;
    const std::span<const HidTouchState> active = fingers(screen);
    const auto known = std::ranges::find_if(active, [this](const HidTouchState& touch) {
        return m_finger_touch_ids.contains(touch.finger_id) || m_pending_border_taps.contains(touch.finger_id);
    });
    if (known != active.begin() && known != active.end())
        screen.touches[0] = *known;
    screen.count = 1;
}

void TouchTracker::logTouchTransition(const HidTouchScreenState& screen)
{
    if (screen.count > 0 && m_prev_touch_count == 0)
        log::info("Touch: started, {} point(s), finger_id={}, pos=({},{})",
            screen.count, screen.touches[0].finger_id, screen.touches[0].x, screen.touches[0].y);
    else if (screen.count == 0 && m_prev_touch_count > 0)
        log::info("Touch: released, had {} tracked finger(s)", m_finger_touch_ids.size());
    m_prev_touch_count = screen.count;
}

void TouchTracker::liftMissingFingers(libchiaking::controllers::ControllerInput& input,
    const HidTouchScreenState& screen)
{
    for (auto it = m_finger_touch_ids.begin(); it != m_finger_touch_ids.end();)
    {
        if (isDown(screen, it->first))
        {
            ++it;
            continue;
        }
        if (it->second)
            m_click.lift(input, *it->second, it->first);
        it = m_finger_touch_ids.erase(it);
    }
}

void TouchTracker::dropLiftedBorderTaps(const HidTouchScreenState& screen)
{
    for (auto pt = m_pending_border_taps.begin(); pt != m_pending_border_taps.end();)
    {
        if (isDown(screen, pt->first))
        {
            ++pt;
            continue;
        }
        log::info("Touch: pending border tap for finger_id={} lifted before commit", pt->first);
        pt = m_pending_border_taps.erase(pt);
    }
}

void TouchTracker::releaseLiftedOverlay(const HidTouchScreenState& screen)
{
    if (!m_overlay_drag_finger || isDown(screen, *m_overlay_drag_finger))
        return;
    releaseOverlay();
    m_overlay_drag_finger.reset();
}

auto TouchTracker::contact(const HidTouchState& touch) const -> Contact
{
    const float trackpadMaxX = m_is_ps5 ? 1919.0f : 1920.0f;
    const float trackpadMaxY = m_is_ps5 ? 1079.0f : 942.0f;
    return Contact{
        .finger = touch.finger_id,
        .rawX = touch.x,
        .rawY = touch.y,
        .x = static_cast<uint16_t>(touch.x * (trackpadMaxX / static_cast<float>(touchscreenMaxX))),
        .y = static_cast<uint16_t>(touch.y * (trackpadMaxY / static_cast<float>(touchscreenMaxY))),
    };
}

void TouchTracker::trackContact(libchiaking::controllers::ControllerInput& input, const Contact& contact,
    gesture::TimePoint now)
{
    if (m_overlay_drag_finger == contact.finger)
    {
        dragOverlay(contact.rawX, contact.rawY);
        return;
    }

    const auto pending = m_pending_border_taps.find(contact.finger);
    if (pending != m_pending_border_taps.end())
    {
        advanceBorderTap(input, pending, contact, now);
        return;
    }

    const auto tracked = m_finger_touch_ids.find(contact.finger);
    if (tracked == m_finger_touch_ids.end())
        beginContact(input, contact, now);
    else
        moveContact(input, tracked->second, contact);
}

void TouchTracker::beginContact(libchiaking::controllers::ControllerInput& input, const Contact& contact,
    gesture::TimePoint now)
{
    if (grabOverlay(contact.rawX, contact.rawY))
    {
        m_overlay_drag_finger = contact.finger;
        return;
    }

    if (isBorder(contact))
    {
        m_pending_border_taps[contact.finger] =
            {static_cast<uint16_t>(contact.rawX), static_cast<uint16_t>(contact.rawY), now};
        log::info("Touch: pending border tap for finger_id={} raw=({},{})",
            contact.finger, contact.rawX, contact.rawY);
        return;
    }

    const std::optional<TouchId> touch = pressContact(input, contact);
    log::info("Touch: new finger_id={} -> touch_id={}, raw=({},{}) mapped=({},{})",
        contact.finger, touch, contact.rawX, contact.rawY, contact.x, contact.y);
    if (!touch)
        log::warning("Touch: no free touch slots (max {})", libchiaking::controllers::ControllerState{}.touches.size());
}

void TouchTracker::advanceBorderTap(libchiaking::controllers::ControllerInput& input,
    std::map<uint32_t, PendingBorderTap>::iterator pending, const Contact& contact, gesture::TimePoint now)
{
    if (movedBeyondTap(pending->second, contact))
    {
        commitBorderSwipe(input, contact);
        m_pending_border_taps.erase(pending);
    }
    else if (now - pending->second.downAt >= gesture::BorderTapCommitDelay)
    {
        commitBorderTap(input, contact, now);
        m_pending_border_taps.erase(pending);
    }
}

void TouchTracker::commitBorderSwipe(libchiaking::controllers::ControllerInput& input, const Contact& contact)
{
    const std::optional<TouchId> touch = pressContact(input, contact);
    log::info("Touch: border swipe committed finger_id={} -> touch_id={} at mapped=({},{})",
        contact.finger, touch, contact.x, contact.y);
}

void TouchTracker::commitBorderTap(libchiaking::controllers::ControllerInput& input, const Contact& contact,
    gesture::TimePoint now)
{
    const std::optional<TouchId> touch = pressContact(input, contact);
    m_click.schedule(touch, now);
    m_session.triggerBorderFlash();
    log::info("Touch: border tap committed (touch first, button in 67 ms, pos frozen) finger_id={} -> touch_id={} at mapped=({},{})",
        contact.finger, touch, contact.x, contact.y);
}

void TouchTracker::moveContact(libchiaking::controllers::ControllerInput& input, std::optional<TouchId> touch,
    const Contact& contact)
{
    if (!touch || m_click.frozen(*touch))
        return;
    input.move_touch(touch->value(), contact.x, contact.y);
    log::debug("Touch: move touch_id={} mapped=({},{})", *touch, contact.x, contact.y);
}

auto TouchTracker::pressContact(libchiaking::controllers::ControllerInput& input, const Contact& contact)
    -> std::optional<TouchId>
{
    m_click.fireDeferredRelease(input);
    const std::optional<TouchId> touch = startTouch(input, contact.x, contact.y);
    m_finger_touch_ids[contact.finger] = touch;
    return touch;
}

bool TouchTracker::grabOverlay(uint32_t rawX, uint32_t rawY)
{
    if (TouchClaim* claim = m_session.touchClaim())
        return claim->grab(touchFraction(rawX, rawY));
    akira::platform::VideoRenderer* renderer = m_session.getVideoRenderer();
    return renderer && renderer->overlayTouchBegin(rawX * screenScaleX(), rawY * screenScaleY());
}

void TouchTracker::dragOverlay(uint32_t rawX, uint32_t rawY)
{
    if (TouchClaim* claim = m_session.touchClaim())
        claim->drag(touchFraction(rawX, rawY));
    else if (akira::platform::VideoRenderer* renderer = m_session.getVideoRenderer())
        renderer->overlayTouchMove(rawX * screenScaleX(), rawY * screenScaleY());
}

void TouchTracker::releaseOverlay()
{
    if (TouchClaim* claim = m_session.touchClaim())
        claim->release();
    else if (akira::platform::VideoRenderer* renderer = m_session.getVideoRenderer())
        renderer->overlayTouchEnd();
}

float TouchTracker::screenScaleX() const
{
    return static_cast<float>(m_window.width()) / static_cast<float>(touchscreenMaxX);
}

float TouchTracker::screenScaleY() const
{
    return static_cast<float>(m_window.height()) / static_cast<float>(touchscreenMaxY);
}

auto TouchTracker::stickDirectionValid(const std::vector<uint64_t>& combo, const Sticks& sticks) -> bool
{
    return std::ranges::none_of(combo, [&sticks](uint64_t hidBtn) {
        if (hidBtn == HidNpadButton_StickRUp || hidBtn == HidNpadButton_StickRDown)
            return std::abs(sticks.right.x) > std::abs(sticks.right.y);
        if (hidBtn == HidNpadButton_StickRLeft || hidBtn == HidNpadButton_StickRRight)
            return std::abs(sticks.right.y) > std::abs(sticks.right.x);
        if (hidBtn == HidNpadButton_StickLUp || hidBtn == HidNpadButton_StickLDown)
            return std::abs(sticks.left.x) > std::abs(sticks.left.y);
        if (hidBtn == HidNpadButton_StickLLeft || hidBtn == HidNpadButton_StickLRight)
            return std::abs(sticks.left.y) > std::abs(sticks.left.x);
        return false;
    });
}

void TouchTracker::updateSyntheticSwipes(libchiaking::controllers::ControllerInput& input,
    const akira::platform::Pad& pad, u64 buttons, gesture::TimePoint now)
{
    const std::shared_ptr<const ButtonMapping> mapping = m_controllers.buttonMapping();
    const Sticks sticks{ .left = pad.stickPos(0), .right = pad.stickPos(1) };

    for (std::size_t direction = 0; direction < m_swipes.size(); direction++)
        updateSwipe(input, direction, *mapping, buttons, sticks, now);
}

void TouchTracker::updateSwipe(libchiaking::controllers::ControllerInput& input, std::size_t direction,
    const ButtonMapping& mapping, u64 buttons, const Sticks& sticks, gesture::TimePoint now)
{
    if (!m_controllers.isButtonEnabled(swipeButtons[direction]))
    {
        cancelSwipe(input, direction);
        return;
    }

    const auto found = mapping.find(swipeButtons[direction]);
    if (found == mapping.end() || found->second.empty())
    {
        m_swipes[direction].buttonWasPressed = false;
        return;
    }

    const bool comboHeld = std::ranges::all_of(found->second,
        [buttons](uint64_t hidBtn) { return (buttons & hidBtn) != 0; });
    const bool directionValid = !comboHeld || stickDirectionValid(found->second, sticks);

    if (comboHeld && !directionValid)
        log::debug("Swipe {}: combo held but stick direction invalid (L={},{} R={},{})",
            swipeNames[direction], sticks.left.x, sticks.left.y, sticks.right.x, sticks.right.y);

    const bool pressed = comboHeld && directionValid;
    if (m_swipes[direction].touchId)
        advanceSwipe(input, direction, pressed, now);
    else
        beginSwipe(input, direction, pressed, now);
}

void TouchTracker::cancelSwipe(libchiaking::controllers::ControllerInput& input, std::size_t direction)
{
    SyntheticSwipe& swipe = m_swipes[direction];
    swipe.buttonWasPressed = false;
    if (!swipe.touchId)
        return;
    log::info("Swipe {}: disabled mid-swipe, stopping touch_id={}", swipeNames[direction], *swipe.touchId);
    input.stop_touch(swipe.touchId->value());
    swipe.touchId.reset();
}

void TouchTracker::beginSwipe(libchiaking::controllers::ControllerInput& input, std::size_t direction, bool pressed,
    gesture::TimePoint now)
{
    SyntheticSwipe& swipe = m_swipes[direction];
    if (pressed && !swipe.buttonWasPressed)
    {
        swipe.path = swipePath(direction);
        swipe.touchId = startTouch(input, swipe.path.startX, swipe.path.startY);
        if (swipe.touchId)
        {
            swipe.startedAt = now;
            log::info("Swipe {}: started touch_id={}, start=({},{}) end=({},{}) duration=300 ms",
                swipeNames[direction], *swipe.touchId, swipe.path.startX, swipe.path.startY,
                swipe.path.endX, swipe.path.endY);
        }
        else
        {
            log::warning("Swipe {}: no free touch slots", swipeNames[direction]);
        }
    }
    swipe.buttonWasPressed = pressed;
}

void TouchTracker::advanceSwipe(libchiaking::controllers::ControllerInput& input, std::size_t direction,
    bool pressed, gesture::TimePoint now)
{
    SyntheticSwipe& swipe = m_swipes[direction];
    const auto elapsed = now - swipe.startedAt;
    if (elapsed >= gesture::SwipeDuration)
    {
        log::info("Swipe {}: completed, final pos=({},{}), touch_id={}",
            swipeNames[direction], swipe.path.endX, swipe.path.endY, *swipe.touchId);
        input.stop_touch(swipe.touchId->value());
        swipe.touchId.reset();
        swipe.buttonWasPressed = pressed;
        return;
    }
    const int16_t x = gesture::interpolate(swipe.path.startX, swipe.path.endX, elapsed, gesture::SwipeDuration);
    const int16_t y = gesture::interpolate(swipe.path.startY, swipe.path.endY, elapsed, gesture::SwipeDuration);
    input.move_touch(swipe.touchId->value(), x, y);
}

auto TouchTracker::swipePath(std::size_t direction) const -> SwipePath
{
    const int16_t padMaxX = m_is_ps5 ? 1919 : 1920;
    const int16_t padMaxY = m_is_ps5 ? 1079 : 942;
    const int16_t midX = static_cast<int16_t>(padMaxX / 2);
    const int16_t midY = static_cast<int16_t>(padMaxY / 2);
    const std::array<SwipePath, 4> paths{{
        { midX, padMaxY, midX, 0 },
        { midX, 0, midX, padMaxY },
        { padMaxX, midY, 0, midY },
        { 0, midY, padMaxX, midY },
    }};
    return paths[direction];
}

}
