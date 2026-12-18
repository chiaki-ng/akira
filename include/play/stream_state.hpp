#pragma once

#include <atomic>

#include "play/stream_profile.hpp"

namespace akira::settings {
class DeveloperSettings;
}

namespace akira::play {

class StreamSettings;

class StreamState {
public:
    StreamState(const StreamSettings& stream, settings::DeveloperSettings& developer);

    StreamState(const StreamState&) = delete;
    StreamState& operator=(const StreamState&) = delete;

    bool isActive() const { return active.load(std::memory_order_acquire); }
    void setActive(bool value);

    StreamProfile profile() const { return activeProfile; }
    void setProfile(StreamProfile value) { activeProfile = value; }

    bool easuEnabled() const;
    int easuTargetHeight() const;

private:
    const StreamSettings& stream;
    settings::DeveloperSettings& developer;

    std::atomic<bool> active{ false };
    StreamProfile activeProfile = StreamProfile::Local;
};

}
