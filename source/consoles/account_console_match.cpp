#include "consoles/account_console_match.hpp"

#include <algorithm>
#include <cstddef>

#include "consoles/console_entry.hpp"
#include "util/text_format.hpp"

namespace akira::consoles {

AccountConsoleMatch::AccountConsoleMatch(const std::vector<ConsoleFacts>& known, std::string_view name,
                                         libchiaking::consoles::DeviceUid duid, bool ps5)
    : remote(remoteFor(known, name, duid))
    , home(homeFor(known, name, duid, ps5))
{
}

std::string AccountConsoleMatch::remoteFor(const std::vector<ConsoleFacts>& known, std::string_view name,
                                           const libchiaking::consoles::DeviceUid& duid)
{
    const auto same = std::ranges::find_if(known, [&duid](const ConsoleFacts& facts) {
        return facts.type == HostType::Remote && facts.remoteDuid == duid;
    });
    if (same != known.end())
        return same->catalogName;

    std::string plain = ConsoleEntry::remoteName(name);
    const ConsoleFacts* taken = named(known, plain);
    if (!taken || (taken->type == HostType::Remote && !taken->remoteDuid))
        return plain;
    const std::string id = duid.text();
    const std::size_t shown = std::min<std::size_t>(id.size(), 4);
    return ConsoleEntry::remoteName(akira::text::format("{} ({})", name, id.substr(id.size() - shown)));
}

std::optional<std::string> AccountConsoleMatch::homeFor(const std::vector<ConsoleFacts>& known, std::string_view name,
                                                        const libchiaking::consoles::DeviceUid& duid, bool ps5)
{
    auto local = [](const ConsoleFacts& facts) { return facts.type != HostType::Remote && facts.paired; };
    const auto same = std::ranges::find_if(known, [&](const ConsoleFacts& facts) {
        return local(facts) && facts.remoteDuid == duid;
    });
    if (same != known.end())
        return same->catalogName;

    auto candidate = [&](const ConsoleFacts& facts) {
        return local(facts) && !facts.remoteDuid && facts.ps5 == ps5
            && (facts.catalogName == name || facts.consoleName == name);
    };
    if (std::ranges::count_if(known, candidate) != 1)
        return std::nullopt;
    return std::ranges::find_if(known, candidate)->catalogName;
}

const ConsoleFacts* AccountConsoleMatch::named(const std::vector<ConsoleFacts>& known, std::string_view catalogName)
{
    const auto found = std::ranges::find(known, catalogName, &ConsoleFacts::catalogName);
    return found == known.end() ? nullptr : &*found;
}

}
