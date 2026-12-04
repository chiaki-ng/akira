#include "platform/haptics/couch/provider.hpp"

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

}
