#include "test_util.hpp"

#include "accounts/cooldown.hpp"

using akira::accounts::ActionState;
using akira::accounts::Cooldown;
using namespace std::chrono_literals;

TEST(cooldown_is_ready_until_started)
{
    const Cooldown cooldown(60s, 5s);
    CHECK(cooldown.status(false, 1'000).state == ActionState::Ready);
    CHECK(cooldown.status(true, 1'000).state == ActionState::Busy);
}

TEST(cooldown_waits_longer_after_success_and_rounds_seconds_up)
{
    Cooldown cooldown(60s, 5s);
    cooldown.start(true, 0);
    const auto waiting = cooldown.status(false, 500'000);
    CHECK(waiting.state == ActionState::CoolingDown);
    CHECK_EQ(waiting.secondsRemaining, 60);
    CHECK(cooldown.status(false, 60'000'000).state == ActionState::Ready);

    cooldown.start(false, 0);
    CHECK_EQ(cooldown.status(false, 0).secondsRemaining, 5);
    CHECK(cooldown.status(true, 0).state == ActionState::Busy);
}
