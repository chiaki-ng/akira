#include "test_util.hpp"

#include "consoles/account_console_match.hpp"

#include <optional>
#include <string>
#include <utility>
#include <vector>

using akira::consoles::AccountConsoleMatch;
using akira::consoles::ConsoleFacts;
using akira::consoles::HostType;
using libchiaking::consoles::DeviceUid;

namespace {

DeviceUid uid(char digit)
{
    return *DeviceUid::parse(std::string(DeviceUid::text_length, digit));
}

ConsoleFacts entry(std::string name, HostType type, std::optional<char> remote = std::nullopt)
{
    ConsoleFacts facts;
    facts.catalogName = name;
    facts.name = name;
    facts.consoleName = std::move(name);
    facts.type = type;
    facts.paired = true;
    facts.ps5 = true;
    if (remote)
        facts.remoteDuid = uid(*remote);
    return facts;
}

}

TEST(account_console_match_pairs_a_console_with_its_home_twin_by_name)
{
    const AccountConsoleMatch match({entry("PS5", HostType::Discovered)}, "PS5", uid('1'), true);
    CHECK(match.remoteEntry() == "PS5 (Remote)");
    CHECK(match.homeEntry() == std::optional<std::string>("PS5"));
}

TEST(account_console_match_reuses_the_remote_entry_saved_before_its_duid)
{
    const AccountConsoleMatch match({entry("PS5", HostType::Discovered), entry("PS5 (Remote)", HostType::Remote)},
                                    "PS5", uid('1'), true);
    CHECK(match.remoteEntry() == "PS5 (Remote)");
}

TEST(account_console_match_follows_a_renamed_console_by_its_duid)
{
    const AccountConsoleMatch match({entry("Den", HostType::Discovered, '1'), entry("Den (Remote)", HostType::Remote, '1')},
                                    "Living room", uid('1'), true);
    CHECK(match.remoteEntry() == "Den (Remote)");
    CHECK(match.homeEntry() == std::optional<std::string>("Den"));
}

TEST(account_console_match_gives_a_same_named_console_its_own_entries)
{
    ConsoleFacts second = entry("PS5 (bbbb)", HostType::Discovered);
    second.consoleName = "PS5";
    const AccountConsoleMatch match({entry("PS5", HostType::Discovered, '1'), second,
                                     entry("PS5 (Remote)", HostType::Remote, '1')},
                                    "PS5", uid('2'), true);
    CHECK(match.remoteEntry() == "PS5 (2222) (Remote)");
    CHECK(match.homeEntry() == std::optional<std::string>("PS5 (bbbb)"));
}

TEST(account_console_match_finds_a_disambiguated_home_by_its_console_name)
{
    ConsoleFacts disambiguated = entry("PS5 (bbbb)", HostType::Discovered);
    disambiguated.consoleName = "PS5";
    const AccountConsoleMatch match({disambiguated}, "PS5", uid('1'), true);
    CHECK(match.remoteEntry() == "PS5 (Remote)");
    CHECK(match.homeEntry() == std::optional<std::string>("PS5 (bbbb)"));
}

TEST(account_console_match_leaves_an_ambiguous_home_unlinked)
{
    ConsoleFacts second = entry("PS5 (bbbb)", HostType::Discovered);
    second.consoleName = "PS5";
    const AccountConsoleMatch match({entry("PS5", HostType::Discovered), second}, "PS5", uid('1'), true);
    CHECK(!match.homeEntry());
}

TEST(account_console_match_ignores_homes_it_cannot_be)
{
    ConsoleFacts ps4 = entry("PS5", HostType::Discovered);
    ps4.ps5 = false;
    ConsoleFacts unpaired = entry("PS5", HostType::Manual);
    unpaired.paired = false;
    CHECK(!AccountConsoleMatch({ps4}, "PS5", uid('1'), true).homeEntry());
    CHECK(!AccountConsoleMatch({unpaired}, "PS5", uid('1'), true).homeEntry());
    CHECK(!AccountConsoleMatch({entry("PS5", HostType::Discovered, '2')}, "PS5", uid('1'), true).homeEntry());
}

TEST(account_console_match_never_takes_over_a_local_entry_with_the_remote_name)
{
    const AccountConsoleMatch match({entry("PS5 (Remote)", HostType::Manual)}, "PS5", uid('1'), true);
    CHECK(match.remoteEntry() == "PS5 (1111) (Remote)");
}
