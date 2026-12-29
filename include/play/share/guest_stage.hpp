#pragma once

#include <libchiaking/play_types.hpp>

namespace akira::play::share {

class GuestStage {
public:
    virtual ~GuestStage() = default;

    virtual void describeStream(const libchiaking::media::StreamDescription& description) = 0;
    virtual auto submitVideo(const libchiaking::media::VideoUnit& unit) -> libchiaking::media::VideoResult = 0;
    virtual auto submitAudio(const libchiaking::media::AudioUnit& unit) -> libchiaking::media::AudioResult = 0;
    virtual void feel(const libchiaking::controllers::ControllerFeedback& feedback) = 0;
    virtual void readPad(libchiaking::controllers::ControllerInput& input) = 0;
    virtual void releasePad() = 0;
};

}
