#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <memory>
#include <span>
#include <vector>

#include <switch.h>

#include "platform/pads/couch/controller_timing.hpp"
#include "platform/pads/couch/pad_path.hpp"
#include "platform/pads/provider.hpp"
#include "platform/pads/rumble.hpp"
#include "play/couch_seats.hpp"
#include "play/sample_cadence.hpp"

namespace akira::play {
class InputManager;
}

namespace akira::platform::couch
{

struct PadPathInfo {
    bool available = false;
    uint64_t generation = 0;
    akira::platform::PadPathKind kind = akira::platform::PadPathKind::JoyCon;
};

class CouchPadProvider final : public PadProvider, public play::CouchSeats
{
public:
    CouchPadProvider(const play::ControllerSettings& controllers, platform::PadRumble& rumble);

    void open() override;
    void close() override;
    platform::Pad* acquire(Callbacks& callbacks) override;
    platform::Pad* current() override;
    std::vector<platform::PadDescription> scanPads() const override;
    play::RumbleProfile primaryRumbleProfile() const override;

    void readSecondaryPads(play::InputManager& input, std::span<libchiaking::controllers::ControllerInput> states,
                           uint8_t& count) override;
    void routeSeatFeedback(uint8_t, const libchiaking::controllers::ControllerFeedback&) override {}
    void fillStreamStats(play::StreamStats&) override {}

    [[nodiscard]] bool reserveSeat(uint8_t slot) override;
    void releaseSeat(uint8_t slot) override;
    void couchLeave(HidNpadIdType npad) override;
    std::map<HidNpadIdType, uint8_t> couchRoster() const override;
    uint8_t CouchPadIndexForController(HidNpadIdType npad) override;

    void beginCouchJoin() override;
    void cancelCouchJoin() override;
    void tickCouchClaim() override;
    float couchClaimProgress() const override;
    void setOnCouchJoined(std::function<void(HidNpadIdType, uint8_t)> cb) override;
    void setOnCouchDisconnected(std::function<void(HidNpadIdType, uint8_t)> cb) override;
    void setOnPadArrived(std::function<void(HidNpadIdType)> cb) override;
    bool isClaimableNpad(HidNpadIdType npad) const override;
    HidNpadIdType boundNpad() const override;
    void resolvePadArrival() override;
    void selectNpad(HidNpadIdType npad) override;

    std::vector<platform::PadDescription> describePads() override;
    bool holdsPickCombo(HidNpadIdType npad) const override;
    std::vector<int> batteryLevels(const platform::PadDescription& pad) const override;

    PadPathInfo pathInfo() const;

private:
    static constexpr HidNpadIdType kNoNpad = (HidNpadIdType)0xff;

    static std::vector<platform::PadDescription> scan();
    static uint64_t heldButtons(HidNpadIdType npad);

    std::unique_ptr<PadPath> makePath(const platform::PadDescription& desc) const;
    std::unique_ptr<PadPath> defaultPath() const;
    void setPathLocked(std::unique_ptr<PadPath> path);
    uint8_t couchJoinLocked(HidNpadIdType npad);
    void couchLeaveLocked(HidNpadIdType npad);
    uint8_t couchPadCountLocked() const;
    bool slotTakenLocked(uint8_t slot) const;
    bool isClaimableNpadLocked(HidNpadIdType npad) const;
    void pollCouchClaim(Callbacks& callbacks);
    void pollPadArrivals(Callbacks& callbacks);
    uint64_t couchNpadMask() const;

    const play::ControllerSettings& m_controllers;
    platform::PadRumble& m_rumble;

    std::unique_ptr<PadPath> m_path;
    uint64_t m_path_generation = 0;

    HidNpadIdType m_bound_npad = kNoNpad;
    std::map<HidNpadIdType, uint8_t> m_couch_roster;
    std::set<uint8_t> m_reserved_slots;
    std::map<HidNpadIdType, std::unique_ptr<PadPath>> m_secondary_paths;
    std::map<HidNpadIdType, timing::TimePoint> m_secondary_missing_since;
    std::vector<platform::PadDescription> m_couch_pads;
    timing::TimePoint m_couch_pads_read{};
    bool m_couch_claim_active = false;
    std::map<HidNpadIdType, timing::TimePoint> m_claim_started_at;
    std::function<void(HidNpadIdType, uint8_t)> m_on_couch_joined;
    std::function<void(HidNpadIdType, uint8_t)> m_on_couch_disconnected;
    std::function<void(HidNpadIdType)> m_on_pad_arrived;
    uint32_t m_connected_mask = 0;
    uint32_t m_announced_mask = 0;
    bool     m_arrival_primed = false;
    bool     m_arrival_pending = false;
    play::SampleCadence m_arrival_cadence{timing::ArrivalPollPeriod};
};

}
