#include "platform/haptics/couch/provider.hpp"

#include <algorithm>

#include "platform/pad_settings/hid/provider.hpp"
#include "platform/pads/couch/provider.hpp"
#include "play/controller_settings.hpp"
#include "play/haptic_manager.hpp"

namespace akira::platform::couch
{

CouchHapticsProvider::CouchHapticsProvider(const CouchPadProvider& pads, const play::ControllerSettings& controllers)
    : m_pads(pads)
    , m_controllers(controllers)
{
}

void CouchHapticsProvider::prepare(play::HapticManager& haptics)
{
    const PadPathInfo path = m_pads.pathInfo();
    if (path.generation == m_profile_generation)
        return;
    m_profile_generation = path.generation;
    if (!path.available)
        return;

    haptics.setProfile(m_controllers.rumbleProfile(
        hid::HidPadSettingsProvider::resolveKey(m_controllers, path.kind == platform::PadPathKind::JoyCon)));
}

bool CouchHapticsProvider::play(play::HapticManager& haptics, std::span<const std::int16_t> stereo)
{
    std::uint32_t peakLeft = 0;
    std::uint32_t peakRight = 0;
    for (std::size_t index = 0; index + 1 < stereo.size(); index += 2)
    {
        const std::int32_t left = stereo[index];
        const std::int32_t right = stereo[index + 1];
        peakLeft = std::max(peakLeft, static_cast<std::uint32_t>(left < 0 ? -left : left));
        peakRight = std::max(peakRight, static_cast<std::uint32_t>(right < 0 ? -right : right));
    }

    const play::HapticIntensity intensity = haptics.profile().haptic_intensity;
    m_left = follow(m_left, motorLevel(peakLeft, intensity));
    m_right = follow(m_right, motorLevel(peakRight, intensity));
    haptics.emitHaptic(m_left, m_right);
    return true;
}

float CouchHapticsProvider::motorLevel(std::uint32_t peak, play::HapticIntensity intensity)
{
    const std::uint32_t doubled = peak * 2;
    if (intensity == play::HapticIntensity::Off || doubled <= kNoiseFloor)
        return 0.0f;
    const std::uint32_t level = std::clamp(scaled(doubled, intensity), kMotorFloor, kFullScale);
    return static_cast<float>(level) / static_cast<float>(kFullScale);
}

std::uint32_t CouchHapticsProvider::scaled(std::uint32_t value, play::HapticIntensity intensity)
{
    switch (intensity)
    {
        case play::HapticIntensity::VeryWeak: return value / 5;
        case play::HapticIntensity::Weak: return value / 2;
        case play::HapticIntensity::Strong: return value * 2;
        case play::HapticIntensity::VeryStrong: return value * 5;
        default: return value;
    }
}

float CouchHapticsProvider::follow(float envelope, float target)
{
    const float next = target > envelope ? target : envelope * kRelease + target * (1.0f - kRelease);
    return next < kSilence ? 0.0f : next;
}

}
