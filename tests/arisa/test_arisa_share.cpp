#include "test_util.hpp"

#include "arisa/fake_share_table.hpp"
#include "fake_strings.hpp"
#include "play/ui/share_model.hpp"
#include "play/ui/share_join.hpp"

using akira::play::CouchProfileChoice;
using akira::play::share::GuestId;
using akira::play::share::GuestStep;
using akira::play::ui::ShareModel;
using tests::FakeShareTable;

TEST(share_model_hosts_and_reports_a_failed_start)
{
    FakeShareTable table;
    const tests::FakeStrings text({});
    ShareModel share(table, text);
    table.accept = false;
    share.start();
    CHECK(share.view().get().failure == ShareModel::Failure::Start);
    CHECK(!share.view().get().hosting.has_value());
    table.accept = true;
    share.start();
    CHECK(!share.view().get().failure.has_value());
    REQUIRE(share.view().get().hosting.has_value());
    CHECK(share.view().get().hosting->code == "ABCD-EFGH");
    share.stop();
    CHECK(!share.view().get().hosting.has_value());
}

TEST(share_model_asks_for_a_profile_before_seating_on_ps5)
{
    FakeShareTable table;
    table.listed = { { .id = GuestId{ 4 }, .step = GuestStep::Waiting } };
    table.choices = { CouchProfileChoice{ .profileId = *akira::accounts::ProfileId::create(7), .label = "mika" } };
    const tests::FakeStrings text({});
    ShareModel share(table, text);
    share.start();
    share.tick();
    CHECK(table.settled == 1);
    REQUIRE(share.view().get().rows.size() == 1);
    CHECK(share.view().get().rows.front().standing == ShareModel::Standing::Waiting);
    CHECK(share.takeArrival());
    CHECK(!share.takeArrival());
    share.giveSeat(GuestId{ 4 });
    CHECK(table.given.empty());
    REQUIRE(share.view().get().profiles.size() == 1);
    share.chooseProfile(share.view().get().profiles.front().id);
    REQUIRE(table.given.size() == 1);
    CHECK(!share.view().get().choosing.has_value());
    CHECK(share.view().get().rows.front().standing == ShareModel::Standing::Seated);
    CHECK(share.view().get().rows.front().tone == akira::play::SeatBoard::Tone::Ready);
}

TEST(share_model_reports_a_seat_it_could_not_give_and_removes_a_guest)
{
    FakeShareTable table;
    table.console5 = false;
    table.listed = { { .id = GuestId{ 1 }, .step = GuestStep::Waiting } };
    const tests::FakeStrings text({});
    ShareModel share(table, text);
    share.start();
    table.accept = false;
    share.giveSeat(GuestId{ 1 });
    CHECK(share.view().get().failure == ShareModel::Failure::Seat);
    CHECK(share.view().get().rows.front().standing == ShareModel::Standing::Waiting);
    share.remove(GuestId{ 1 });
    CHECK(share.view().get().rows.empty());
}

TEST(share_model_shares_controls_from_the_profile_choice)
{
    FakeShareTable table;
    table.listed = { { .id = GuestId{ 4 }, .step = GuestStep::Waiting } };
    const tests::FakeStrings text({});
    ShareModel share(table, text);
    share.start();
    share.giveSeat(GuestId{ 4 });
    REQUIRE(share.view().get().choosing.has_value());
    share.giveSharedControls(*share.view().get().choosing);
    REQUIRE(table.sharing.size() == 1);
    CHECK(table.sharing.front() == GuestId{ 4 });
    CHECK(table.given.empty());
    CHECK(!share.view().get().choosing.has_value());
    CHECK(share.view().get().rows.front().standing == ShareModel::Standing::SharingControls);
    CHECK(share.view().get().rows.front().status == "akira/share/guest_sharing_controls");
}

TEST(share_model_moves_a_guest_between_a_seat_and_shared_controls)
{
    FakeShareTable table;
    table.listed = { { .id = GuestId{ 4 }, .step = GuestStep::Waiting } };
    table.choices = { CouchProfileChoice{ .profileId = *akira::accounts::ProfileId::create(7), .label = "mika" } };
    const tests::FakeStrings text({});
    ShareModel share(table, text);
    share.start();
    share.giveSeat(GuestId{ 4 });
    share.chooseProfile(*akira::accounts::ProfileId::create(7));
    CHECK(share.view().get().rows.front().standing == ShareModel::Standing::Seated);
    share.giveSharedControls(GuestId{ 4 });
    CHECK(share.view().get().rows.front().standing == ShareModel::Standing::SharingControls);
    share.giveSeat(GuestId{ 4 });
    REQUIRE(share.view().get().choosing.has_value());
    share.chooseProfile(*akira::accounts::ProfileId::create(7));
    CHECK(table.given.size() == 2);
    CHECK(share.view().get().rows.front().standing == ShareModel::Standing::Seated);
}

TEST(share_model_keeps_the_seat_when_controls_cannot_be_shared)
{
    FakeShareTable table;
    table.listed = { { .id = GuestId{ 4 }, .step = GuestStep::Playing, .seat = FakeShareTable::SeatNumber::create(1) } };
    const tests::FakeStrings text({});
    ShareModel share(table, text);
    share.start();
    table.accept = false;
    share.giveSharedControls(GuestId{ 4 });
    CHECK(share.view().get().failure == ShareModel::Failure::Seat);
    CHECK(share.view().get().rows.front().standing == ShareModel::Standing::Seated);
}

TEST(share_model_forgets_a_guest_who_leaves_while_choosing)
{
    FakeShareTable table;
    table.listed = { { .id = GuestId{ 1 }, .step = GuestStep::Waiting } };
    const tests::FakeStrings text({});
    ShareModel share(table, text);
    share.start();
    share.giveSeat(GuestId{ 1 });
    CHECK(share.view().get().choosing.has_value());
    table.listed.clear();
    share.tick();
    CHECK(!share.view().get().choosing.has_value());
    CHECK(!share.back());
}

TEST(share_join_checks_what_was_typed_before_joining)
{
    using akira::play::ui::ShareJoin;
    tests::FakeShareDoor door;
    ShareJoin join(door);
    CHECK(join.view().get().host == "192.168.20.31");
    join.submit("not an address", "", "ABCDEFGH");
    CHECK(join.view().get().problem == ShareJoin::Problem::Address);
    join.submit("0.0.0.0", "", "ABCDEFGH");
    CHECK(join.view().get().problem == ShareJoin::Problem::Address);
    join.submit("192.168.1.20", "", "ABC");
    CHECK(join.view().get().problem == ShareJoin::Problem::Code);
    CHECK(door.joined.empty());
    join.submit("192.168.1.20", "", "abcd-efgh");
    CHECK(!join.view().get().problem.has_value());
    REQUIRE(door.joined.size() == 1);
    CHECK(door.joined.front().host.port == 9298);
    CHECK(door.joined.front().code.shown() == "ABCD-EFGH");
    join.submit(" 203.0.113.7:40000 ", "", "ABCDEFGH");
    REQUIRE(door.joined.size() == 2);
    CHECK(door.joined.back().host.port == 40000);
    for (const char* wrong : { "203.0.113.7:", "203.0.113.7:0", "203.0.113.7:70000", "203.0.113.7:12x", ":9298", "" })
    {
        join.submit(wrong, "", "ABCDEFGH");
        CHECK(join.view().get().problem == ShareJoin::Problem::Address);
    }
    CHECK(door.joined.size() == 2);
}

TEST(share_model_waits_while_sharing_opens)
{
    using Phase = akira::play::share::ShareTable::Phase;
    FakeShareTable table;
    const tests::FakeStrings text({});
    ShareModel model(table, text);
    model.start();
    table.stage = Phase::Opening;
    model.tick();
    CHECK(model.view().get().phase == Phase::Opening);
    CHECK(!model.view().get().hosting.has_value());
    CHECK(!model.view().get().failure.has_value());
    table.stage = Phase::Failed;
    model.tick();
    CHECK(model.view().get().failure == ShareModel::Failure::Start);
}

TEST(share_join_takes_an_address_with_the_port_a_router_gave_it)
{
    using akira::play::ui::ShareJoin;
    tests::FakeShareDoor door;
    ShareJoin join(door);
    const libchiaking::platform::SocketEndpoint host{ libchiaking::platform::IpAddress::ipv4({ 203, 0, 113, 7 }), 51820 };
    join.submit("203.0.113.7:51820", "", "ABCD-EFGH");
    join.submit("203.0.113.7-51820", "", "ABCD-EFGH");
    REQUIRE(door.joined.size() == 2);
    CHECK(door.joined.front().host == host);
    CHECK(door.joined.back().host == host);
    join.submit("203.0.113.7:", "", "ABCD-EFGH");
    CHECK(join.view().get().problem == ShareJoin::Problem::Address);
    join.submit("203.0.113.7", "51820", "ABCDEFGH");
    REQUIRE(door.joined.size() == 3);
    CHECK(door.joined.back().host == host);
    for (const char* wrong : { "0", "70000", "51x" })
    {
        join.submit("203.0.113.7", wrong, "ABCDEFGH");
        CHECK(join.view().get().problem == ShareJoin::Problem::Address);
    }
    join.submit("203.0.113.7", "51820", "ABCDEFGH");
    CHECK(join.view().get().host == "203.0.113.7");
    CHECK(join.view().get().port == "51820");
    CHECK(join.view().get().code == "ABCDEFGH");
    door.joined.pop_back();
    join.submit("203.0.113.7:51820", "51820", "ABCDEFGH");
    CHECK(join.view().get().problem == ShareJoin::Problem::Address);
    CHECK(door.joined.size() == 3);
}

TEST(share_model_calls_a_guest_and_reports_a_bad_code)
{
    FakeShareTable table;
    const tests::FakeStrings text({});
    ShareModel model(table, text);
    model.start();
    model.useHolepunch();
    CHECK(model.view().get().way == ShareModel::Way::Holepunch);
    CHECK(model.view().get().hosting->holepunch.has_value());
    table.accept = false;
    model.call("nonsense", "");
    CHECK(model.view().get().failure == ShareModel::Failure::GuestAddress);
    table.accept = true;
    model.call("198.51.100.24", "40123");
    CHECK(!model.view().get().failure.has_value());
    REQUIRE(table.called.size() == 2);
    CHECK(table.called.back() == "198.51.100.24:40123");
    model.usePort();
    CHECK(model.view().get().way == ShareModel::Way::Port);
    model.stop();
    CHECK(model.view().get().way == ShareModel::Way::None);
}
