#include "platform/pads/couch/pad_path.hpp"

#include <algorithm>

#include "platform/pads/couch/pad_path_hos.hpp"
#include "play/controller_settings.hpp"

namespace akira::platform::couch {

LegacyPadPath::LegacyPadPath(const play::ControllerSettings& controllers, platform::PadRumble& rumble)
    : m_controllers(controllers)
    , m_rumble(rumble)
{
    padInitializeDefault(&m_pad);
    padUpdate(&m_pad);

    hidGetSixAxisSensorHandles(&m_sixaxis[0], 1, HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld);
    hidGetSixAxisSensorHandles(&m_sixaxis[1], 1, HidNpadIdType_No1, HidNpadStyleTag_NpadFullKey);
    hidGetSixAxisSensorHandles(&m_sixaxis[2], 2, HidNpadIdType_No1, HidNpadStyleTag_NpadJoyDual);
    for (const HidSixAxisSensorHandle handle : m_sixaxis)
        StartSixAxisSensorShared(handle);
}

LegacyPadPath::~LegacyPadPath()
{
    for (const HidSixAxisSensorHandle handle : m_sixaxis)
        StopSixAxisSensorShared(handle);
}

bool LegacyPadPath::poll()
{
    padUpdate(&m_pad);
    m_buttons = padGetButtons(&m_pad);
    return true;
}

std::optional<HidSixAxisSensorState> LegacyPadPath::readGyro()
{
    const uint64_t styleSet = padGetStyleSet(&m_pad);

    if (styleSet & HidNpadStyleTag_NpadHandheld)
        return readSixAxis(m_sixaxis[0]);

    if (styleSet & HidNpadStyleTag_NpadFullKey)
        return readSixAxis(m_sixaxis[1]);

    if (!(styleSet & HidNpadStyleTag_NpadJoyDual))
        return std::nullopt;

    const uint64_t attrib = padGetAttributes(&m_pad);
    const bool leftConnected  = attrib & HidNpadAttribute_IsLeftConnected;
    const bool rightConnected = attrib & HidNpadAttribute_IsRightConnected;

    bool useLeft  = false;
    bool useRight = false;

    switch (m_controllers.gyroSource()) {
        case play::GyroSource::Left:  useLeft  = leftConnected;  break;
        case play::GyroSource::Right: useRight = rightConnected; break;
        case play::GyroSource::Auto:
        default:
            if (leftConnected)       useLeft  = true;
            else if (rightConnected) useRight = true;
            break;
    }

    if (useLeft)
        return readSixAxis(m_sixaxis[2]);
    if (useRight)
        return readSixAxis(m_sixaxis[3]);
    return std::nullopt;
}

void LegacyPadPath::resetMotion()
{
    for (const HidSixAxisSensorHandle handle : m_sixaxis)
        hidResetSixAxisSensorFusionParameters(handle);
}

void LegacyPadPath::sendRumble(float left, float right, float freqLow, float freqHigh)
{
    const float amp = std::clamp(std::max(left, right), 0.0f, 1.0f);

    m_rumble.playerOne({ .freqLow = freqLow, .freqHigh = freqHigh, .ampLow = amp, .ampHigh = amp });
}

void LegacyPadPath::setExcludedNpads(uint64_t mask)
{
    if (mask == m_excluded)
        return;
    m_excluded = mask;

    constexpr uint64_t base = (1UL << HidNpadIdType_No1) | (1UL << HidNpadIdType_Handheld);
    uint64_t use = base & ~mask;
    if (!use)
        use = 1UL << HidNpadIdType_Handheld;

    padInitializeWithMask(&m_pad, use);
    padUpdate(&m_pad);
    m_buttons = padGetButtons(&m_pad);
}

} // namespace akira::platform::couch
