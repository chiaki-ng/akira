#include "play/stream_state.hpp"
#include "play/stream_settings.hpp"
#include "settings/developer_settings.hpp"

namespace akira::play {

StreamState::StreamState(const StreamSettings& stream, settings::DeveloperSettings& developer)
    : stream(stream), developer(developer)
{
}

void StreamState::setActive(bool value)
{
    active.store(value, std::memory_order_release);
    developer.followStream(value);
}

bool StreamState::easuEnabled() const
{
    return stream.fsrEnabled(activeProfile);
}

int StreamState::easuTargetHeight() const
{
    return stream.upscaleTargetHeight(activeProfile, stream.videoResolution(activeProfile));
}

}
