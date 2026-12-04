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
    bool play(play::HapticManager&, std::span<const std::int16_t>) override { return false; }

private:
    const CouchPadProvider& m_pads;
    const play::ControllerSettings& m_controllers;
    std::uint64_t m_profile_generation = 0;
};

}
