#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <vector>

#include <switch.h>

#include "platform/pads/pad.hpp"

namespace akira::play
{

class CouchSeats
{
public:
    static constexpr uint8_t kNoCouchSlot = 0xff;

    virtual ~CouchSeats() = default;

    virtual std::vector<platform::PadDescription> describePads() = 0;
    virtual std::map<HidNpadIdType, uint8_t> couchRoster() const = 0;
    virtual uint8_t CouchPadIndexForController(HidNpadIdType npad) = 0;
    virtual bool holdsPickCombo(HidNpadIdType npad) const = 0;
    virtual std::vector<int> batteryLevels(const platform::PadDescription& pad) const = 0;

    [[nodiscard]] virtual bool reserveSeat(uint8_t slot) = 0;
    virtual void releaseSeat(uint8_t slot) = 0;
    virtual void couchLeave(HidNpadIdType npad) = 0;
    virtual void beginCouchJoin() = 0;
    virtual void cancelCouchJoin() = 0;
    virtual void tickCouchClaim() = 0;
    virtual float couchClaimProgress() const = 0;
    virtual bool isClaimableNpad(HidNpadIdType npad) const = 0;
    virtual HidNpadIdType boundNpad() const = 0;
    virtual void resolvePadArrival() = 0;
    virtual void selectNpad(HidNpadIdType npad) = 0;

    virtual void setOnCouchJoined(std::function<void(HidNpadIdType, uint8_t)> cb) = 0;
    virtual void setOnCouchDisconnected(std::function<void(HidNpadIdType, uint8_t)> cb) = 0;
    virtual void setOnPadArrived(std::function<void(HidNpadIdType)> cb) = 0;
};

}
