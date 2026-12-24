#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include <libchiaking/play_types.hpp>
#include <vector>

#include <libchiaking/consoles_types.hpp>

#include "consoles/host_type.hpp"
#include "consoles/registration.hpp"
#include "consoles/remote_duid.hpp"

namespace akira::consoles {

struct HostRecord {
    std::string nickname;
    std::string serverNickname;
    int64_t consoleId = 0;
    HostType hostType = HostType::Discovered;
    std::string hostAddr;
    std::optional<libchiaking::consoles::Firmware> firmware;
    std::optional<libchiaking::consoles::HardwareId> hardwareId;
    std::optional<libchiaking::AccessCode> consolePin;
    int haptic = -1;
    std::optional<std::uint32_t> pinnedTakionVersion;
    std::optional<libchiaking::media::VideoCodec> codec;
    RemoteDuid remoteDuid;
    std::vector<Registration> legacyRegistrations;
    std::vector<int64_t> manualProfiles;
};

}
