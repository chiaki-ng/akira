#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <libchiaking/consoles_types.hpp>

#include "consoles/console_facts.hpp"

namespace akira::consoles {

class AccountConsoleMatch {
public:
    AccountConsoleMatch(const std::vector<ConsoleFacts>& known, std::string_view name,
                        libchiaking::consoles::DeviceUid duid, bool ps5);

    const std::string& remoteEntry() const { return remote; }
    const std::optional<std::string>& homeEntry() const { return home; }

private:
    static std::string remoteFor(const std::vector<ConsoleFacts>& known, std::string_view name,
                                 const libchiaking::consoles::DeviceUid& duid);
    static std::optional<std::string> homeFor(const std::vector<ConsoleFacts>& known, std::string_view name,
                                              const libchiaking::consoles::DeviceUid& duid, bool ps5);
    static const ConsoleFacts* named(const std::vector<ConsoleFacts>& known, std::string_view catalogName);

    std::string remote;
    std::optional<std::string> home;
};

}
