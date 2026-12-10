#pragma once

#include <cstdint>

#include "platform/haptics/provider.hpp"

namespace akira::play
{
class ControllerSettings;
}

namespace akira::platform::couch
{

class CouchPadProvider;

class CouchHapticsProvider final : public HapticsProvider
{
public:
    CouchHapticsProvider(const CouchPadProvider& pads, const play::ControllerSettings& controllers);

    play::RumbleSource effectiveSource(play::RumbleSource configured) const override { return configured; }
    void prepare(play::HapticManager& haptics) override;
    bool play(play::HapticManager& haptics, std::span<const std::int16_t> stereo) override;

private:
    static constexpr std::uint32_t kNoiseFloor = 100;
    static constexpr std::uint32_t kMotorFloor = 3u << 8;
    static constexpr std::uint32_t kFullScale = 0xffffu;
    static constexpr float kRelease = 0.75f;
    static constexpr float kSilence = 2.0f / 255.0f;

    static float motorLevel(std::uint32_t peak, play::HapticIntensity intensity);
    static std::uint32_t scaled(std::uint32_t value, play::HapticIntensity intensity);
    static float follow(float envelope, float target);

    const CouchPadProvider& m_pads;
    const play::ControllerSettings& m_controllers;
    std::uint64_t m_profile_generation = 0;
    float m_left = 0.0f;
    float m_right = 0.0f;
};

}
