#include "play/touchpad_click.hpp"

#include "log/log.hpp"

namespace akira::play {

void TouchpadClick::schedule(std::optional<TouchId> touch, gesture::TimePoint now)
{
    const gesture::TimePoint pressAt = now + gesture::TouchpadButtonDelay;
    m_pulse = Pulse{ .pressAt = pressAt, .releaseAt = pressAt + gesture::TouchpadButtonHold };
    m_active_click_touch_id = touch;
}

void TouchpadClick::lift(libchiaking::controllers::ControllerInput& input, TouchId touch, std::uint32_t finger)
{
    if (m_pulse)
    {
        m_deferred_release_touch_id = touch;
        log::debug("Touch: defer stop_touch={} until button hold completes", touch);
        return;
    }
    log::debug("Touch: stop touch_id={} for finger_id={}", touch, finger);
    input.stop_touch(touch.value());
}

void TouchpadClick::fireDeferredRelease(libchiaking::controllers::ControllerInput& input)
{
    if (!m_deferred_release_touch_id)
        return;
    log::info("Touch: deferred stop_touch={} fires now", *m_deferred_release_touch_id);
    input.stop_touch(m_deferred_release_touch_id->value());
    m_deferred_release_touch_id.reset();
    m_active_click_touch_id.reset();
}

void TouchpadClick::update(libchiaking::controllers::ControllerInput& input, gesture::TimePoint now)
{
    if (!m_pulse)
    {
        fireDeferredRelease(input);
        return;
    }
    if (now >= m_pulse->releaseAt)
    {
        m_pulse.reset();
        fireDeferredRelease(input);
    }
    else if (now >= m_pulse->pressAt)
    {
        input.state().buttons |= static_cast<std::uint32_t>(libchiaking::controllers::ControllerButton::touchpad);
    }
}

void TouchpadClick::reset()
{
    m_pulse.reset();
    m_deferred_release_touch_id.reset();
    m_active_click_touch_id.reset();
}

}
