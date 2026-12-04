#ifndef AKIRA_INPUT_PAD_PATH_HPP
#define AKIRA_INPUT_PAD_PATH_HPP

#include <switch.h>

#include <libchiaking/play_types.hpp>

#include <cstdint>

#include "platform/pads/pad.hpp"
#include "platform/pads/rumble.hpp"

namespace akira::play {
class ControllerSettings;
}

namespace akira::platform::couch {

class PadPath : public platform::Pad {
public:
    virtual platform::PadPathKind kind() const = 0;

    virtual const char* label() const = 0;

    virtual HidNpadIdType   npad()  const = 0;
    virtual HidNpadStyleTag style() const = 0;

    virtual void setExcludedNpads(uint64_t) {}
};

class LegacyPadPath : public PadPath {
public:
    LegacyPadPath(const play::ControllerSettings& controllers, platform::PadRumble& rumble);
    ~LegacyPadPath() override;

    platform::PadPathKind kind() const override { return platform::PadPathKind::JoyCon; }
    const char* label() const override { return "Default"; }

    HidNpadIdType   npad()  const override { return HidNpadIdType_No1; }
    HidNpadStyleTag style() const override { return (HidNpadStyleTag)padGetStyleSet(&m_pad); }

    bool poll() override;
    HidAnalogStickState stickPos(int index) const override { return padGetStickPos(&m_pad, index); }
    void readTriggers(libchiaking::controllers::ControllerState&) override {}
    std::optional<HidSixAxisSensorState> readGyro() override;
    void resetMotion() override;
    void sendRumble(float left, float right, float freqLow, float freqHigh) override;

    uint64_t heldButtons() const override { return m_buttons; }

    void setExcludedNpads(uint64_t mask) override;

private:
    const play::ControllerSettings& m_controllers;
    platform::PadRumble&   m_rumble;
    PadState               m_pad{};
    uint64_t               m_buttons = 0;
    uint64_t               m_excluded = 0;
    HidSixAxisSensorHandle m_sixaxis[4]{};
};

} // namespace akira::platform::couch

#endif // AKIRA_INPUT_PAD_PATH_HPP
