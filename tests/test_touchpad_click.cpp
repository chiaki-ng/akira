#include "test_util.hpp"

#include <algorithm>

#include "play/touchpad_click.hpp"

using akira::play::TouchId;
using akira::play::TouchpadClick;
using libchiaking::controllers::ControllerButton;
using libchiaking::controllers::ControllerInput;
using namespace akira::play::gesture;

static auto touchpadPressed(const ControllerInput& input) -> bool
{
    return (input.state().buttons & static_cast<std::uint32_t>(ControllerButton::touchpad)) != 0;
}

static auto holdsTouch(const ControllerInput& input, TouchId touch) -> bool
{
    return std::ranges::any_of(input.state().touches,
        [touch](const auto& slot) { return slot.id == static_cast<std::int8_t>(touch.value()); });
}

static auto startTouch(ControllerInput& input) -> TouchId
{
    return TouchId(*input.start_touch(100, 200));
}

TEST(touchpad_click_presses_the_button_between_delay_and_hold)
{
    ControllerInput input;
    TouchpadClick click;
    const TimePoint start{};
    click.schedule(startTouch(input), start);

    click.update(input, start + TouchpadButtonDelay - LegacyFramePeriod);
    CHECK(!touchpadPressed(input));

    click.update(input, start + TouchpadButtonDelay);
    CHECK(touchpadPressed(input));

    input.state().buttons = 0;
    click.update(input, start + TouchpadButtonDelay + TouchpadButtonHold);
    CHECK(!touchpadPressed(input));
}

TEST(touchpad_click_defers_a_lift_until_the_hold_ends)
{
    ControllerInput input;
    TouchpadClick click;
    const TimePoint start{};
    const TouchId touch = startTouch(input);
    click.schedule(touch, start);

    click.lift(input, touch, 7);
    CHECK(holdsTouch(input, touch));

    click.update(input, start + TouchpadButtonDelay);
    CHECK(holdsTouch(input, touch));

    click.update(input, start + TouchpadButtonDelay + TouchpadButtonHold);
    CHECK(!holdsTouch(input, touch));
}

TEST(touchpad_click_lifts_at_once_without_a_pulse)
{
    ControllerInput input;
    TouchpadClick click;
    const TouchId touch = startTouch(input);

    click.lift(input, touch, 7);
    CHECK(!holdsTouch(input, touch));
}

TEST(touchpad_click_freezes_the_clicked_touch_until_its_release_fires)
{
    ControllerInput input;
    TouchpadClick click;
    const TimePoint start{};
    const TouchId touch = startTouch(input);
    const TouchId other = startTouch(input);
    click.schedule(touch, start);

    CHECK(click.frozen(touch));
    CHECK(!click.frozen(other));

    click.lift(input, touch, 7);
    click.update(input, start + TouchpadButtonDelay + TouchpadButtonHold);
    CHECK(!click.frozen(touch));
}

TEST(touchpad_click_keeps_freezing_a_touch_still_held_after_the_hold)
{
    ControllerInput input;
    TouchpadClick click;
    const TimePoint start{};
    const TouchId touch = startTouch(input);
    click.schedule(touch, start);

    click.update(input, start + TouchpadButtonDelay + TouchpadButtonHold);
    CHECK(click.frozen(touch));
    CHECK(holdsTouch(input, touch));
}

TEST(touchpad_click_fires_a_deferred_release_on_demand)
{
    ControllerInput input;
    TouchpadClick click;
    const TimePoint start{};
    const TouchId touch = startTouch(input);
    click.schedule(touch, start);
    click.lift(input, touch, 7);

    click.fireDeferredRelease(input);
    CHECK(!holdsTouch(input, touch));
    CHECK(!click.frozen(touch));
}

TEST(touchpad_click_without_a_touch_still_pulses_the_button)
{
    ControllerInput input;
    TouchpadClick click;
    const TimePoint start{};
    click.schedule(std::nullopt, start);

    click.update(input, start + TouchpadButtonDelay);
    CHECK(touchpadPressed(input));
}

TEST(touchpad_click_reset_forgets_ids_that_set_idle_reissues)
{
    ControllerInput input;
    TouchpadClick click;
    const TimePoint start{};
    const TouchId stale = startTouch(input);
    click.schedule(stale, start);
    click.lift(input, stale, 7);

    input.set_idle();
    click.reset();
    const TouchId fresh = startTouch(input);
    CHECK(fresh == stale);
    CHECK(!click.frozen(fresh));

    click.update(input, start + TouchpadButtonDelay);
    CHECK(!touchpadPressed(input));
    click.update(input, start + TouchpadButtonDelay + TouchpadButtonHold);
    CHECK(holdsTouch(input, fresh));
}
