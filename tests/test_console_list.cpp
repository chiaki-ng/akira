#include "test_util.hpp"

#include "consoles/console_list.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

using akira::consoles::ConsoleEntry;
using akira::consoles::ConsoleFacts;
using akira::consoles::ConsoleList;
using akira::consoles::HostType;

namespace {

ConsoleFacts console(std::string name, HostType type)
{
    ConsoleFacts facts;
    facts.catalogName = name;
    facts.name = std::move(name);
    facts.type = type;
    facts.ps5 = true;
    facts.presence = libchiaking::consoles::Presence::unknown;
    return facts;
}

ConsoleFacts paired(std::string name, HostType type)
{
    ConsoleFacts facts = console(std::move(name), type);
    facts.paired = true;
    return facts;
}

ConsoleFacts homePs4(std::string name)
{
    ConsoleFacts facts = paired(std::move(name), HostType::Discovered);
    facts.ps5 = false;
    facts.discovered = true;
    return facts;
}

ConsoleFacts primaryPs4()
{
    ConsoleFacts facts = console("Main PS4 Console (Remote)", HostType::Remote);
    facts.ps5 = false;
    facts.discovered = true;
    facts.primaryPs4 = true;
    return facts;
}

libchiaking::consoles::DeviceUid duid(char digit)
{
    return *libchiaking::consoles::DeviceUid::parse(std::string(libchiaking::consoles::DeviceUid::text_length, digit));
}

libchiaking::consoles::HardwareId hardware(char digit)
{
    return *libchiaking::consoles::HardwareId::parse(std::string(libchiaking::consoles::HardwareId::digit_count, digit));
}

ConsoleFacts home(std::string name, char id)
{
    ConsoleFacts facts = paired(std::move(name), HostType::Discovered);
    facts.discovered = true;
    facts.hardwareId = hardware(id);
    return facts;
}

ConsoleFacts internet(std::string name, std::optional<char> uid, std::optional<char> id)
{
    ConsoleFacts facts = paired(std::move(name), HostType::Remote);
    facts.discovered = true;
    if (uid)
        facts.remoteDuid = duid(*uid);
    if (id)
        facts.hardwareId = hardware(*id);
    return facts;
}

std::vector<std::string> names(const std::vector<ConsoleEntry>& entries)
{
    std::vector<std::string> out;
    for (const auto& entry : entries)
        out.push_back(entry.facts().catalogName);
    return out;
}

}

TEST(console_list_shows_nothing_without_a_profile)
{
    ConsoleList list({paired("A", HostType::Discovered)}, ConsoleList::Profile::None);
    CHECK(list.shown().empty());
    CHECK(!list.hasProfile());
}

TEST(console_list_hides_unknown_consoles_and_keeps_order)
{
    ConsoleFacts discovered = console("B", HostType::Discovered);
    discovered.discovered = true;
    ConsoleList list({paired("A", HostType::Auto), discovered, console("C", HostType::Discovered),
                      console("D", HostType::Manual)},
                     ConsoleList::Profile::Signed);
    CHECK(names(list.shown()) == std::vector<std::string>({"A", "B", "D"}));
}

TEST(console_list_hides_remote_consoles_on_a_legacy_profile)
{
    std::vector<ConsoleFacts> consoles{paired("Home", HostType::Discovered), paired("Home (Remote)", HostType::Remote)};
    CHECK(names(ConsoleList(consoles, ConsoleList::Profile::Legacy).shown()) == std::vector<std::string>({"Home"}));
    CHECK(ConsoleList(consoles, ConsoleList::Profile::Signed).shown().front().routes().size() == 2u);
}

TEST(console_list_links_only_to_paired_local_consoles)
{
    ConsoleList list({paired("Home", HostType::Discovered), paired("Far (Remote)", HostType::Remote),
                      console("New", HostType::Discovered)},
                     ConsoleList::Profile::Signed);
    CHECK(list.linkTargets() == std::vector<std::string>({"Home"}));
}

TEST(console_entry_strips_remote_suffix)
{
    CHECK_EQ(ConsoleEntry(paired("Living Room (Remote)", HostType::Remote), false).displayName(),
             std::string("Living Room"));
    CHECK_EQ(ConsoleEntry(paired("Living Room (Remote)", HostType::Manual), false).displayName(),
             std::string("Living Room (Remote)"));
    CHECK_EQ(ConsoleEntry(paired(" (Remote)", HostType::Remote), false).displayName(), std::string(" (Remote)"));
}

TEST(console_entry_badges)
{
    CHECK(ConsoleEntry(console("a", HostType::Remote), false).badge() == ConsoleEntry::Badge::Remote);
    CHECK(ConsoleEntry(console("a", HostType::Manual), false).badge() == ConsoleEntry::Badge::Manual);
    CHECK(ConsoleEntry(console("a", HostType::Auto), false).badge() == ConsoleEntry::Badge::Auto);
    CHECK(ConsoleEntry(console("a", HostType::Discovered), false).badge() == ConsoleEntry::Badge::Local);
}

TEST(console_entry_remote_needing_a_link_offers_link)
{
    ConsoleFacts remote = console("Far (Remote)", HostType::Remote);
    remote.needsLink = true;
    remote.canPairOverInternet = true;
    ConsoleEntry withTargets(remote, true);
    CHECK(withTargets.status() == ConsoleEntry::Status::Link);
    CHECK(withTargets.primaryAction() == ConsoleEntry::Action::Link);
    CHECK(withTargets.dimmed());

    ConsoleEntry noTargets(remote, false);
    CHECK(noTargets.primaryAction() != ConsoleEntry::Action::Link);

    remote.canPairOverInternet = false;
    CHECK(ConsoleEntry(remote, false).primaryAction() == ConsoleEntry::Action::Link);
}

TEST(console_entry_remote_ps4_connects_over_internet_pairing)
{
    ConsoleFacts ps4 = console("Far (Remote)", HostType::Remote);
    ps4.ps5 = false;
    ConsoleEntry entry(ps4, false);
    CHECK(entry.status() == ConsoleEntry::Status::Ready);
    CHECK(!entry.dimmed());
    CHECK(entry.primaryAction() == ConsoleEntry::Action::Connect);
}

TEST(console_entry_unpaired_discovered_offers_register)
{
    ConsoleFacts found = console("New", HostType::Discovered);
    found.discovered = true;
    ConsoleEntry entry(found, false);
    CHECK(entry.status() == ConsoleEntry::Status::Register);
    CHECK(entry.primaryAction() == ConsoleEntry::Action::Register);

    ConsoleFacts unseen = console("Gone", HostType::Discovered);
    CHECK(ConsoleEntry(unseen, false).status() == ConsoleEntry::Status::Presence);
    CHECK(!ConsoleEntry(unseen, false).primaryAction().has_value());
    unseen.canPairOverInternet = true;
    CHECK(ConsoleEntry(unseen, false).primaryAction() == ConsoleEntry::Action::Register);
}

TEST(console_entry_standby_wakes_only_at_home)
{
    ConsoleFacts sleeping = paired("Home", HostType::Discovered);
    sleeping.presence = libchiaking::consoles::Presence::rest_mode;
    CHECK(ConsoleEntry(sleeping, false).status() == ConsoleEntry::Status::Standby);
    CHECK(ConsoleEntry(sleeping, false).primaryAction() == ConsoleEntry::Action::Wake);

    ConsoleFacts remote = paired("Far (Remote)", HostType::Remote);
    remote.presence = libchiaking::consoles::Presence::rest_mode;
    CHECK(ConsoleEntry(remote, false).status() == ConsoleEntry::Status::Standby);
    CHECK(ConsoleEntry(remote, false).primaryAction() == ConsoleEntry::Action::Connect);
}

TEST(console_entry_paired_and_ready_is_ready)
{
    ConsoleFacts ready = paired("Home", HostType::Discovered);
    ready.presence = libchiaking::consoles::Presence::ready;
    CHECK(ConsoleEntry(ready, false).status() == ConsoleEntry::Status::Ready);
    CHECK(ConsoleEntry(ready, false).primaryAction() == ConsoleEntry::Action::Connect);

    ConsoleFacts unknown = paired("Home", HostType::Discovered);
    CHECK(ConsoleEntry(unknown, false).status() == ConsoleEntry::Status::Presence);
    CHECK(ConsoleEntry(unknown, false).primaryAction() == ConsoleEntry::Action::Connect);
    CHECK(ConsoleEntry(paired("Far (Remote)", HostType::Remote), false).status() == ConsoleEntry::Status::Ready);
}

TEST(console_entry_options_follow_pairing_and_route)
{
    using Option = ConsoleEntry::Option;
    ConsoleFacts home = paired("Home", HostType::Discovered);
    home.hasAddress = true;
    CHECK(ConsoleEntry(home, false).options()
          == std::vector<Option>({Option::ConsolePin, Option::SetAddress, Option::TakionVersion, Option::Delete}));

    CHECK(ConsoleEntry(console("New", HostType::Discovered), false).options()
          == std::vector<Option>({Option::AddAddress}));

    ConsoleFacts typed = console("192.168.1.140", HostType::Manual);
    typed.hasAddress = true;
    CHECK(ConsoleEntry(typed, false).options() == std::vector<Option>({Option::SetAddress, Option::Delete}));

    CHECK(ConsoleEntry(paired("Far (Remote)", HostType::Remote), false).options()
          == std::vector<Option>({Option::AddAddress, Option::TakionVersion, Option::Delete}));
}

TEST(console_list_folds_the_internet_half_into_its_home_console)
{
    ConsoleFacts home = paired("PS5", HostType::Discovered);
    home.discovered = true;
    ConsoleFacts internet = paired("PS5 (Remote)", HostType::Remote);
    internet.discovered = true;
    ConsoleList list({home, internet}, ConsoleList::Profile::Signed);
    const auto shown = list.shown();
    CHECK(names(shown) == std::vector<std::string>({"PS5"}));
    CHECK(shown.front().routes()
        == std::vector<ConsoleEntry::Route>({ConsoleEntry::Route::Home, ConsoleEntry::Route::Internet}));
    CHECK(shown.front().preferredRoute() == ConsoleEntry::Route::Home);
    CHECK(shown.front().over(ConsoleEntry::Route::Internet).facts().catalogName == "PS5 (Remote)");
}

TEST(console_list_prefers_the_internet_when_the_console_is_not_home)
{
    ConsoleList list({paired("PS5", HostType::Discovered), paired("PS5 (Remote)", HostType::Remote)},
                     ConsoleList::Profile::Signed);
    const auto shown = list.shown();
    CHECK(names(shown) == std::vector<std::string>({"PS5"}));
    CHECK(shown.front().preferredRoute() == ConsoleEntry::Route::Internet);
}

TEST(console_list_keeps_an_unpaired_internet_console_apart)
{
    ConsoleFacts internet = console("PS5 (Remote)", HostType::Remote);
    internet.discovered = true;
    internet.needsLink = true;
    ConsoleList list({paired("Other", HostType::Discovered), internet}, ConsoleList::Profile::Signed);
    CHECK(names(list.shown()) == std::vector<std::string>({"Other", "PS5 (Remote)"}));
    CHECK(list.shown().front().routes() == std::vector<ConsoleEntry::Route>({ConsoleEntry::Route::Home}));
}

TEST(console_list_offers_only_home_on_a_legacy_profile)
{
    ConsoleList list({paired("PS5", HostType::Discovered), paired("PS5 (Remote)", HostType::Remote)},
                     ConsoleList::Profile::Legacy);
    const auto shown = list.shown();
    CHECK(names(shown) == std::vector<std::string>({"PS5"}));
    CHECK(shown.front().routes() == std::vector<ConsoleEntry::Route>({ConsoleEntry::Route::Home}));
}

TEST(console_list_folds_the_primary_ps4_into_the_only_registered_ps4)
{
    ConsoleList list({homePs4("PS4-890"), primaryPs4()}, ConsoleList::Profile::Signed);
    const auto shown = list.shown();
    CHECK(names(shown) == std::vector<std::string>({"PS4-890"}));
    CHECK(shown.front().routes()
        == std::vector<ConsoleEntry::Route>({ConsoleEntry::Route::Home, ConsoleEntry::Route::Internet}));
    CHECK(shown.front().over(ConsoleEntry::Route::Internet).facts().catalogName == "Main PS4 Console (Remote)");
    CHECK(shown.front().over(ConsoleEntry::Route::Internet).status() == ConsoleEntry::Status::Ready);
    const auto options = shown.front().options();
    CHECK(std::ranges::find(options, ConsoleEntry::Option::Delete) != options.end());
}

TEST(console_list_keeps_the_primary_ps4_apart_beside_several_registered_ps4s)
{
    ConsoleList list({homePs4("Living room"), homePs4("Bedroom"), primaryPs4()}, ConsoleList::Profile::Signed);
    CHECK(names(list.shown())
        == std::vector<std::string>({"Living room", "Bedroom", "Main PS4 Console (Remote)"}));
}

TEST(console_list_never_folds_the_primary_ps4_into_a_ps5)
{
    ConsoleFacts ps5 = paired("PS5", HostType::Discovered);
    ps5.discovered = true;
    ConsoleList list({ps5, homePs4("PS4-890"), primaryPs4()}, ConsoleList::Profile::Signed);
    const auto shown = list.shown();
    CHECK(names(shown) == std::vector<std::string>({"PS5", "PS4-890"}));
    CHECK(shown.front().routes() == std::vector<ConsoleEntry::Route>({ConsoleEntry::Route::Home}));
}

TEST(console_list_hides_the_primary_ps4_once_no_ps4_is_registered)
{
    ConsoleFacts ps5 = paired("PS5", HostType::Discovered);
    ps5.discovered = true;
    ConsoleList list({ps5, primaryPs4()}, ConsoleList::Profile::Signed);
    CHECK(names(list.shown()) == std::vector<std::string>({"PS5"}));
}

TEST(console_list_folds_a_console_whose_ids_match)
{
    ConsoleFacts ps5 = home("PS5", 'a');
    ps5.remoteDuid = duid('1');
    ConsoleList list({ps5, internet("PS5 (Remote)", '1', 'a')}, ConsoleList::Profile::Signed);
    const auto shown = list.shown();
    CHECK(names(shown) == std::vector<std::string>({"PS5"}));
    CHECK(shown.front().over(ConsoleEntry::Route::Internet).facts().catalogName == "PS5 (Remote)");
}

TEST(console_list_folds_a_renamed_console_by_its_duid)
{
    ConsoleFacts ps5 = home("Living room", 'a');
    ps5.remoteDuid = duid('1');
    ConsoleList list({ps5, internet("Den (Remote)", '1', std::nullopt)}, ConsoleList::Profile::Signed);
    const auto shown = list.shown();
    CHECK(names(shown) == std::vector<std::string>({"Living room"}));
    CHECK(shown.front().over(ConsoleEntry::Route::Internet).facts().catalogName == "Den (Remote)");
}

TEST(console_list_folds_a_disambiguated_console_by_its_hardware_id)
{
    ConsoleList list({home("PS5", 'a'), home("PS5 (bbbb)", 'b'), internet("PS5 (Remote)", '1', 'b')},
                     ConsoleList::Profile::Signed);
    const auto shown = list.shown();
    CHECK(names(shown) == std::vector<std::string>({"PS5", "PS5 (bbbb)"}));
    CHECK(shown.front().routes() == std::vector<ConsoleEntry::Route>({ConsoleEntry::Route::Home}));
    CHECK(shown.back().over(ConsoleEntry::Route::Internet).facts().catalogName == "PS5 (Remote)");
}

TEST(console_list_keeps_same_named_consoles_on_their_own_cards)
{
    ConsoleFacts first = home("PS5", 'a');
    first.remoteDuid = duid('1');
    ConsoleFacts second = home("PS5 (bbbb)", 'b');
    second.remoteDuid = duid('2');
    ConsoleList list({first, second, internet("PS5 (Remote)", '2', std::nullopt),
                      internet("PS5 (1111) (Remote)", '1', std::nullopt)},
                     ConsoleList::Profile::Signed);
    const auto shown = list.shown();
    CHECK(names(shown) == std::vector<std::string>({"PS5", "PS5 (bbbb)"}));
    CHECK(shown.front().over(ConsoleEntry::Route::Internet).facts().catalogName == "PS5 (1111) (Remote)");
    CHECK(shown.back().over(ConsoleEntry::Route::Internet).facts().catalogName == "PS5 (Remote)");
}

TEST(console_list_never_folds_by_name_against_a_different_console)
{
    ConsoleFacts ps5 = home("PS5", 'a');
    ps5.remoteDuid = duid('1');
    ConsoleList byDuid({ps5, internet("PS5 (Remote)", '2', std::nullopt)}, ConsoleList::Profile::Signed);
    CHECK(names(byDuid.shown()) == std::vector<std::string>({"PS5", "PS5 (Remote)"}));
    ConsoleList byHardware({home("PS5", 'a'), internet("PS5 (Remote)", std::nullopt, 'b')}, ConsoleList::Profile::Signed);
    CHECK(names(byHardware.shown()) == std::vector<std::string>({"PS5", "PS5 (Remote)"}));
}

TEST(console_list_keeps_the_primary_ps4_apart_from_the_ps4_it_borrows)
{
    ConsoleFacts living = homePs4("Living room");
    living.hardwareId = hardware('a');
    ConsoleFacts primary = primaryPs4();
    primary.hardwareId = hardware('a');
    primary.remoteDuid = libchiaking::consoles::DeviceUid::main_ps4();
    ConsoleList list({living, homePs4("Bedroom"), primary}, ConsoleList::Profile::Signed);
    CHECK(names(list.shown())
        == std::vector<std::string>({"Living room", "Bedroom", "Main PS4 Console (Remote)"}));
}

TEST(console_list_hides_manual_consoles_another_profile_added)
{
    ConsoleFacts theirs = console("192.168.50.98", HostType::Manual);
    theirs.addedElsewhere = true;
    CHECK(names(ConsoleList({theirs}, ConsoleList::Profile::Signed).shown()).empty());

    ConsoleFacts found = theirs;
    found.discovered = true;
    CHECK(names(ConsoleList({found}, ConsoleList::Profile::Signed).shown()) == std::vector<std::string>({"192.168.50.98"}));
    const auto options = ConsoleEntry(found, false).options();
    CHECK(std::ranges::find(options, ConsoleEntry::Option::Delete) == options.end());

    ConsoleFacts mine = console("192.168.50.98", HostType::Manual);
    CHECK(names(ConsoleList({mine}, ConsoleList::Profile::Signed).shown()) == std::vector<std::string>({"192.168.50.98"}));
}

TEST(console_list_hides_ignored_consoles_the_profile_has_not_registered)
{
    const auto mac = hardware('a');
    ConsoleFacts neighbour = console("Neighbour", HostType::Discovered);
    neighbour.discovered = true;
    neighbour.hardwareId = mac;
    ConsoleFacts mine = paired("Mine", HostType::Discovered);
    mine.discovered = true;
    mine.hardwareId = mac;

    CHECK(names(ConsoleList({neighbour}, ConsoleList::Profile::Signed, {mac}).shown()).empty());
    CHECK(names(ConsoleList({neighbour}, ConsoleList::Profile::Signed).shown()) == std::vector<std::string>({"Neighbour"}));
    CHECK(names(ConsoleList({mine}, ConsoleList::Profile::Signed, {mac}).shown()) == std::vector<std::string>({"Mine"}));
}

TEST(console_entry_offers_ignore_only_on_unregistered_found_consoles)
{
    using Option = ConsoleEntry::Option;
    const auto mac = hardware('a');
    ConsoleFacts found = console("Found", HostType::Discovered);
    found.hardwareId = mac;
    CHECK(ConsoleEntry(found, false).options() == std::vector<Option>({Option::AddAddress, Option::Ignore}));

    ConsoleFacts registered = paired("Registered", HostType::Discovered);
    registered.hardwareId = mac;
    const auto options = ConsoleEntry(registered, false).options();
    CHECK(std::ranges::find(options, Option::Ignore) == options.end());

    ConsoleFacts typed = console("10.0.0.2", HostType::Manual);
    typed.hardwareId = mac;
    const auto manual = ConsoleEntry(typed, false).options();
    CHECK(std::ranges::find(manual, Option::Ignore) == manual.end());
}
