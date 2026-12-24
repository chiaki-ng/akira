#include "consoles/console_list.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace akira::consoles {

ConsoleList::ConsoleList(std::vector<ConsoleFacts> consoles, Profile profile,
    std::vector<libchiaking::consoles::HardwareId> ignored)
    : consoles(std::move(consoles))
    , profile(profile)
    , ignoredIds(std::move(ignored))
{
}

ConsoleList::Profile ConsoleList::profileFor(bool hasProfiles, bool legacy)
{
    if (!hasProfiles)
        return Profile::None;
    return legacy ? Profile::Legacy : Profile::Signed;
}

std::vector<ConsoleEntry> ConsoleList::shown() const
{
    std::vector<ConsoleEntry> entries;
    if (!hasProfile())
        return entries;
    const bool targets = std::ranges::any_of(consoles, &ConsoleList::linkable);
    for (const ConsoleFacts& facts : consoles) {
        if (lists(facts) && !folded(facts))
            entries.emplace_back(facts, targets, internetFor(facts));
    }
    return entries;
}

std::vector<std::string> ConsoleList::linkTargets() const
{
    std::vector<std::string> names;
    for (const ConsoleFacts& facts : consoles) {
        if (linkable(facts))
            names.push_back(facts.catalogName);
    }
    return names;
}

ConsoleEntry ConsoleList::entry(ConsoleFacts facts) const
{
    return ConsoleEntry(std::move(facts), std::ranges::any_of(consoles, &ConsoleList::linkable));
}

bool ConsoleList::lists(const ConsoleFacts& facts) const
{
    if (!facts.paired && !facts.discovered && facts.type != HostType::Manual)
        return false;
    if (facts.primaryPs4 && !hasHomePs4())
        return false;
    if (ignored(facts))
        return false;
    if (facts.addedElsewhere && !facts.paired && !facts.discovered)
        return false;
    /*
     * A profile converted from a normal one keeps its "(Remote)" entries in the
     * toml. They are inert without a token, but they would still list and then
     * dead-end on click.
     */
    return !(facts.type == HostType::Remote && profile == Profile::Legacy);
}

std::optional<ConsoleFacts> ConsoleList::internetFor(const ConsoleFacts& home) const
{
    if (profile == Profile::Legacy || home.type == HostType::Remote || !home.paired)
        return std::nullopt;
    const auto twin = std::ranges::find_if(consoles, [&home](const ConsoleFacts& facts) {
        return facts.type == HostType::Remote && facts.paired && sameConsole(home, facts);
    });
    if (twin != consoles.end())
        return *twin;
    const auto found = std::ranges::find_if(consoles, [&home](const ConsoleFacts& facts) {
        return facts.type == HostType::Remote && facts.paired && !otherConsole(home, facts)
            && facts.catalogName == ConsoleEntry::remoteName(home.catalogName);
    });
    if (found != consoles.end())
        return *found;
    if (!soleHomePs4(home))
        return std::nullopt;
    const auto primary = std::ranges::find_if(consoles, &ConsoleFacts::primaryPs4);
    if (primary == consoles.end())
        return std::nullopt;
    return *primary;
}

bool ConsoleList::folded(const ConsoleFacts& facts) const
{
    if (facts.type != HostType::Remote)
        return false;
    return std::ranges::any_of(consoles, [this, &facts](const ConsoleFacts& candidate) {
        const auto internet = internetFor(candidate);
        return internet && internet->catalogName == facts.catalogName;
    });
}

bool ConsoleList::sameConsole(const ConsoleFacts& home, const ConsoleFacts& remote)
{
    if (home.remoteDuid && home.remoteDuid == remote.remoteDuid)
        return true;
    return !remote.primaryPs4 && home.hardwareId && home.hardwareId == remote.hardwareId;
}

bool ConsoleList::otherConsole(const ConsoleFacts& home, const ConsoleFacts& remote)
{
    if (home.remoteDuid && remote.remoteDuid && home.remoteDuid != remote.remoteDuid)
        return true;
    return !remote.primaryPs4 && home.hardwareId && remote.hardwareId && home.hardwareId != remote.hardwareId;
}

bool ConsoleList::linkable(const ConsoleFacts& facts)
{
    return facts.paired && facts.type != HostType::Remote;
}

bool ConsoleList::homePs4(const ConsoleFacts& facts)
{
    return linkable(facts) && !facts.ps5;
}

bool ConsoleList::soleHomePs4(const ConsoleFacts& facts) const
{
    return homePs4(facts) && std::ranges::count_if(consoles, &ConsoleList::homePs4) == 1;
}

bool ConsoleList::ignored(const ConsoleFacts& facts) const
{
    return ConsoleEntry::ignorable(facts) && std::ranges::contains(ignoredIds, *facts.hardwareId);
}

bool ConsoleList::hasHomePs4() const
{
    return std::ranges::any_of(consoles, &ConsoleList::homePs4);
}

}
