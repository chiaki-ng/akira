#pragma once

#include <cstdint>
#include <optional>

#include <libchiaking/play_types.hpp>

#include "play/gesture_timing.hpp"
#include "play/touch_id.hpp"

namespace akira::play {

class TouchpadClick {
public:
    void schedule(std::optional<TouchId> touch, gesture::TimePoint now);
    void lift(libchiaking::controllers::ControllerInput& input, TouchId touch, std::uint32_t finger);
    void fireDeferredRelease(libchiaking::controllers::ControllerInput& input);
    void update(libchiaking::controllers::ControllerInput& input, gesture::TimePoint now);
    void reset();
    auto frozen(TouchId touch) const -> bool { return m_active_click_touch_id == touch; }

private:
    struct Pulse {
        gesture::TimePoint pressAt;
        gesture::TimePoint releaseAt;
    };

    std::optional<Pulse> m_pulse;
    std::optional<TouchId> m_deferred_release_touch_id;
    std::optional<TouchId> m_active_click_touch_id;
};

}
