#ifndef AKIRA_INPUT_PAD_PATH_HOS_HPP
#define AKIRA_INPUT_PAD_PATH_HOS_HPP

#include "platform/pads/couch/pad_path.hpp"
#include "platform/pads/rumble.hpp"

namespace akira::platform::couch {

void StartSixAxisSensorShared(HidSixAxisSensorHandle handle);
void StopSixAxisSensorShared(HidSixAxisSensorHandle handle);

class HosPadPath : public PadPath {
public:
    HosPadPath(HidNpadIdType npad, HidNpadStyleTag style, const play::ControllerSettings& controllers,
               platform::PadRumble& rumble);
    ~HosPadPath() override;

    HidNpadIdType   npad()  const override { return m_npad; }
    HidNpadStyleTag style() const override { return m_style; }

    bool poll() override;
    HidAnalogStickState stickPos(int index) const override;
    void readTriggers(libchiaking::controllers::ControllerState& state) override;
    std::optional<HidSixAxisSensorState> readGyro() override;
    void resetMotion() override;
    void sendRumble(float left, float right, float freqLow, float freqHigh) override;

    uint64_t heldButtons() const override { return m_buttons; }

protected:
    void acquireHandles();
    void releaseHandles();

    const play::ControllerSettings& m_controllers;
    platform::PadRumble& m_rumble;
    PadState        m_pad{};
    HidNpadIdType   m_npad;
    HidNpadStyleTag m_style;
    uint64_t        m_buttons = 0;

    uint64_t m_style_set_at_acquire = 0;

    HidSixAxisSensorHandle m_sixaxis[2]{};
    int                    m_sixaxis_count = 0;
};

class JoyConPath : public HosPadPath {
public:
    using HosPadPath::HosPadPath;

    platform::PadPathKind kind() const override { return platform::PadPathKind::JoyCon; }
    const char* label() const override { return m_style == HidNpadStyleTag_NpadHandheld ? "Handheld" : "Joy-Con (L/R)"; }
};

class SwitchProPath : public HosPadPath {
public:
    SwitchProPath(HidNpadIdType npad, const play::ControllerSettings& controllers, platform::PadRumble& rumble)
        : HosPadPath(npad, HidNpadStyleTag_NpadFullKey, controllers, rumble)
    {
    }

    platform::PadPathKind kind() const override { return platform::PadPathKind::SwitchPro; }
    const char* label() const override { return "Pro Controller"; }
};

} // namespace akira::platform::couch

#endif // AKIRA_INPUT_PAD_PATH_HOS_HPP
