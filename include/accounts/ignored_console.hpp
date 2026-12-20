#pragma once

#include <string>

#include <libchiaking/consoles_types.hpp>

namespace akira::accounts {

struct IgnoredConsole {
    libchiaking::consoles::HardwareId hardwareId;
    std::string name;

    friend bool operator==(const IgnoredConsole&, const IgnoredConsole&) = default;
};

}
