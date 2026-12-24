#pragma once

#include <optional>
#include <string>

#include <libchiaking/consoles.hpp>

#include "consoles/host_type.hpp"

namespace akira::consoles {

struct ConsoleFacts {
    std::string catalogName;
    std::string name;
    std::string consoleName;
    std::optional<libchiaking::consoles::HardwareId> hardwareId;
    std::optional<libchiaking::consoles::DeviceUid> remoteDuid;
    HostType type = HostType::Discovered;
    bool paired = false;
    bool discovered = false;
    bool needsLink = false;
    bool ps5 = false;
    bool canPairOverInternet = false;
    bool hasAddress = false;
    libchiaking::consoles::Presence presence = libchiaking::consoles::Presence::unknown;
    std::string address;
    bool remotePlayDisabled = false;
    bool addedElsewhere = false;
    bool primaryPs4 = false;

    bool standby() const { return presence == libchiaking::consoles::Presence::rest_mode; }
    bool ready() const { return presence == libchiaking::consoles::Presence::ready; }
};

}
