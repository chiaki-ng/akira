#include "test_util.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

#include "play/frame_queue.hpp"
#include "play/generation_timing.hpp"
#include "play/playout_schedule.hpp"
#include "play/present_loop.hpp"
#include "play/refresh_clock.hpp"
#include "play/screen_delay.hpp"

namespace {

using akira::play::FrameQueue;
using akira::play::PlayoutSchedule;
using akira::play::PresentLoop;
using akira::play::PresentTiming;
using akira::play::RefreshClock;
using Show = PlayoutSchedule::Show;
using Clock = PlayoutSchedule::Clock;
using namespace std::chrono_literals;

class SimulatedStream {
public:
    struct Network {
        double jitter = 0.0;
        double driftPpm = 0.0;
        double stallEvery = 0.0;
        double slowDecode = 0.0;
    };

    struct Outcome {
        int shown = 0;
        int uneven = 0;
        double longestWait = 0.0;
    };

    SimulatedStream(std::uint32_t source, std::uint32_t screen, bool generating, Network network)
        : source(source)
        , screen(screen)
        , generating(generating)
        , network(network)
    {
    }

    auto run(int seconds) -> Outcome
    {
        const std::vector<double> arrivals = arrivalTimes(seconds);
        PlayoutSchedule schedule(*PlayoutSchedule::Rhythm::create(source, screen, generating), at(1000.0 / screen).time_since_epoch());
        Outcome outcome;
        std::size_t arrived = 0;
        std::size_t taken = 0;
        long previous = -1;
        for (long refresh = 0; refresh < static_cast<long>(screen) * seconds; ++refresh)
        {
            const double now = static_cast<double>(refresh) * 1000.0 / screen;
            for (; arrived < arrivals.size() && arrivals[arrived] <= now; ++arrived)
                schedule.arrived(at(arrivals[arrived]));
            const PlayoutSchedule::Turn turn = schedule.refreshed(at(now));
            if (turn.advance)
                taken += turn.discard + 1;
            if (turn.show != Show::real)
                continue;
            ++outcome.shown;
            outcome.longestWait = std::max(outcome.longestWait, now - arrivals[taken - 1]);
            if (previous >= 0 && refresh - previous != static_cast<long>(screen / source))
                ++outcome.uneven;
            previous = refresh;
        }
        return outcome;
    }

private:
    static auto at(double milliseconds) -> Clock::time_point
    {
        return Clock::time_point(std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double, std::milli>(milliseconds)));
    }

    auto arrivalTimes(int seconds) const -> std::vector<double>
    {
        std::mt19937 random(7);
        std::vector<double> times;
        for (int frame = 0; frame < static_cast<int>(source) * seconds; ++frame)
        {
            const double sent = frame * 1000.0 / source * (1.0 + network.driftPpm * 1e-6);
            const double delay = network.jitter > 0.0 ? -std::log(1.0 - random() / 4294967296.0) * network.jitter : 0.0;
            double arrival = sent + 5.0 + std::min(delay, 40.0);
            if (const double into = network.stallEvery > 0.0 ? std::fmod(sent, network.stallEvery * 1000.0) : 1000.0;
                sent > 1000.0 && into < 200.0)
                arrival = sent - into + 205.0;
            const bool slow = network.slowDecode > 0.0 && random() % 48 == 0;
            const double decoding = network.slowDecode > 0.0 ? slow ? network.slowDecode : 5.0 : 0.0;
            times.push_back((times.empty() ? arrival : std::max(arrival, times.back())) + decoding);
        }
        return times;
    }

    std::uint32_t source;
    std::uint32_t screen;
    bool generating;
    Network network;
};

class RecordingTarget final : public PresentLoop::Target {
public:
    auto present(PresentTiming::Kind, PresentTiming&) -> std::expected<PresentLoop::Presented, PresentTiming::Miss> override
    {
        presents.fetch_add(1);
        const auto now = PresentLoop::Clock::now();
        return PresentLoop::Presented{ .submitted = now, .presented = now };
    }
    void swapInterval(std::uint32_t) override {}
    auto awaitScene(std::chrono::milliseconds) -> PresentLoop::Scene override { return PresentLoop::Scene::Absent; }
    void advance(const akira::play::Advance&) override { advances.fetch_add(1); }
    void forget() override { forgets.fetch_add(1); }

    std::atomic<int> presents{ 0 };
    std::atomic<int> advances{ 0 };
    std::atomic<int> forgets{ 0 };
};

class TickingScreen final : public akira::play::RefreshSource {
public:
    auto refreshRate() const -> std::uint32_t override { return rate.load(); }
    auto awaitRefresh() -> Clock::time_point override
    {
        std::this_thread::sleep_for(1ms);
        ticks.fetch_add(1);
        return Clock::now();
    }

    std::atomic<std::uint32_t> rate{ 120 };
    std::atomic<int> ticks{ 0 };
};

auto taken(FrameQueue<int>& queue) -> int
{
    const auto arrival = queue.take();
    return arrival ? arrival->frame : 0;
}

auto waitFor(const std::function<bool()>& done) -> bool
{
    for (int attempt = 0; attempt < 400 && !done(); ++attempt)
        std::this_thread::sleep_for(5ms);
    return done();
}

}

TEST(playout_rhythm_needs_a_whole_number_of_refreshes_and_room_to_generate)
{
    using Rhythm = PlayoutSchedule::Rhythm;
    CHECK(!Rhythm::create(60, 50, false).has_value());
    CHECK(!Rhythm::create(60, 90, false).has_value());
    CHECK(!Rhythm::create(0, 60, false).has_value());
    CHECK(!Rhythm::create(60, 60, true)->generates());
    CHECK(Rhythm::create(30, 60, true)->generates());
    CHECK_EQ(Rhythm::create(30, 120, true)->realAt(), 2u);
    CHECK_EQ(Rhythm::create(30, 60, false)->realAt(), 0u);
    CHECK_EQ(Rhythm::create(30, 120, 3)->betweens(), 3u);
    CHECK_EQ(Rhythm::create(60, 120, 3)->betweens(), 1u);
    CHECK_EQ(Rhythm::create(30, 90, 1)->betweens(), 0u);
}

TEST(playout_shows_the_generated_frame_one_refresh_before_the_real_one)
{
    PlayoutSchedule schedule(*PlayoutSchedule::Rhythm::create(30, 60, true), 16'667us);
    const Clock::time_point start{ 1s };
    CHECK(schedule.refreshed(start).show == Show::nothingNew);
    schedule.arrived(start);
    const PlayoutSchedule::Turn first = schedule.refreshed(start + 17ms);
    CHECK(first.advance);
    CHECK(first.show == Show::generated);
    const PlayoutSchedule::Turn second = schedule.refreshed(start + 34ms);
    CHECK(!second.advance);
    CHECK(second.show == Show::real);
}

TEST(playout_drops_only_the_frames_it_has_no_room_for_after_a_burst)
{
    PlayoutSchedule schedule(*PlayoutSchedule::Rhythm::create(60, 60, false), 16'667us);
    const Clock::time_point start{ 1s };
    for (int frame = 0; frame < 5; ++frame)
        schedule.arrived(start);
    const PlayoutSchedule::Turn turn = schedule.refreshed(start + 1ms);
    CHECK_EQ(turn.discard, 2u);
    CHECK(turn.show == Show::real);
    CHECK_EQ(schedule.waiting(), 2u);
}

TEST(playout_is_even_on_a_steady_network_once_it_has_settled)
{
    const auto outcome = SimulatedStream(30, 60, true, {}).run(60);
    CHECK(outcome.uneven <= 1);
    CHECK(outcome.shown >= 1798);
}

TEST(playout_stays_nearly_even_through_jitter_drift_and_stalls)
{
    const std::vector<SimulatedStream::Network> networks{ { .jitter = 4.0 }, { .jitter = 2.0, .driftPpm = 1000.0 },
        { .jitter = 2.0, .driftPpm = -1000.0 }, { .jitter = 2.0, .stallEvery = 15.0 } };
    for (const auto& network : networks)
    {
        for (const auto& [source, screen, generating] : { std::tuple{ 30u, 60u, true }, std::tuple{ 30u, 120u, true }, std::tuple{ 60u, 120u, true }, std::tuple{ 60u, 60u, false } })
        {
            const auto outcome = SimulatedStream(source, screen, generating, network).run(120);
            CHECK(outcome.uneven * 100 < outcome.shown);
            CHECK(outcome.longestWait < 90.0);
        }
    }
}

TEST(playout_rides_out_a_decoder_that_delivers_in_clumps)
{
    const SimulatedStream::Network clumps{ .jitter = 2.0, .slowDecode = 30.0 };
    for (const auto& [source, screen, generating] : { std::tuple{ 60u, 120u, true }, std::tuple{ 60u, 60u, false } })
    {
        const auto outcome = SimulatedStream(source, screen, generating, clumps).run(120);
        CHECK(outcome.uneven * 200 < outcome.shown);
    }
}

TEST(refresh_clock_fills_in_for_missing_refreshes_and_ignores_early_ones)
{
    RefreshClock clock(100);
    const RefreshClock::Clock::time_point start{ 1s };
    CHECK(clock.deadline(start) == start + 12'500us);
    REQUIRE(clock.signalled(start + 10ms).has_value());
    CHECK(!clock.signalled(start + 12ms).has_value());
    CHECK(clock.missed() == start + 20ms);
    CHECK(clock.deadline(start + 22ms) == start + 32'500us);
    CHECK(clock.deadline(start + 500ms) == start + 512'500us);
}

TEST(frame_queue_hands_out_the_due_frame_once)
{
    FrameQueue<int> queue;
    for (int frame = 1; frame <= 4; ++frame)
        queue.push(frame);
    CHECK(!queue.take().has_value());
    queue.advance(1);
    CHECK_EQ(taken(queue), 2);
    CHECK(!queue.take().has_value());
    queue.advance(PresentLoop::Target::allButNewest);
    CHECK_EQ(taken(queue), 4);
    queue.advance(0);
    CHECK(!queue.take().has_value());
}

TEST(present_loop_with_pacing_off_presents_on_arrival_and_never_waits_for_the_screen)
{
    RecordingTarget target;
    TickingScreen screen;
    PresentLoop loop(target, PresentLoop::Pacing{ .stallRepaint = 10s }, akira::play::Playout{}, screen);
    for (int frame = 0; frame < 3; ++frame)
        loop.frameReady();
    CHECK_EQ(target.presents.load(), 3);
    CHECK_EQ(target.advances.load(), 3);
    loop.stop();
    CHECK_EQ(screen.ticks.load(), 0);
}

TEST(present_loop_with_pacing_on_presents_from_the_screens_refreshes)
{
    RecordingTarget target;
    TickingScreen screen;
    PresentLoop loop(target, PresentLoop::Pacing{ .stallRepaint = 10s }, akira::play::Playout{ .sourceRate = 60, .paced = true },
        screen);
    REQUIRE(waitFor([&] { return target.forgets.load() >= 1; }));
    std::this_thread::sleep_for(5ms);
    loop.frameReady();
    CHECK(waitFor([&] { return target.presents.load() == 1; }));
    CHECK_EQ(target.advances.load(), 1);
    screen.rate.store(60);
    CHECK(waitFor([&] { return target.forgets.load() >= 2; }));
    loop.stop();
}

TEST(playout_starts_with_a_whole_refresh_to_generate_in_but_lets_late_frames_through)
{
    PlayoutSchedule schedule(*PlayoutSchedule::Rhythm::create(60, 120, true), 8'333us);
    const Clock::time_point start{ 1s };
    schedule.arrived(start);
    CHECK(!schedule.refreshed(start + 8ms).advance);
    CHECK(schedule.refreshed(start + 9ms).advance);
    CHECK(schedule.refreshed(start + 18ms).show == Show::real);
    schedule.arrived(start + 25ms);
    CHECK(schedule.refreshed(start + 26ms).advance);
}

TEST(playout_gives_back_waiting_time_once_frames_arrive_evenly)
{
    PlayoutSchedule schedule(*PlayoutSchedule::Rhythm::create(60, 120, true), 8'333us);
    Clock::time_point now{ 1s };
    schedule.arrived(now);
    schedule.arrived(now);
    schedule.arrived(now);
    for (int refresh = 0; refresh < 120 * 20; ++refresh)
    {
        now += 8'333us;
        if (refresh % 2 == 0)
            schedule.arrived(now - 1ms);
        CHECK(!schedule.refreshed(now).advance || schedule.waiting() <= 3);
    }
    CHECK(schedule.totals().eased >= 2);
    CHECK_EQ(schedule.totals().starved, 0u);
}

TEST(frame_queue_shows_the_upcoming_frame_without_handing_it_out)
{
    FrameQueue<int> queue;
    CHECK(!queue.upcoming().has_value());
    queue.push(1);
    queue.push(2);
    CHECK_EQ(queue.upcoming().value_or(0), 1);
    queue.advance(0);
    CHECK_EQ(queue.upcoming().value_or(0), 2);
    CHECK_EQ(taken(queue), 1);
}

TEST(generation_timing_sums_up_each_window_and_starts_the_next_one_clean)
{
    using akira::play::GenerationTiming;
    GenerationTiming timing;
    for (std::uint32_t frame = 1; frame < GenerationTiming::window; ++frame)
        CHECK(!timing.measured({ 1ms, 1ms, 0ms, 1ms }));
    const auto first = timing.measured({ 1ms, 1ms, 0ms, 7ms });
    REQUIRE(first.has_value());
    CHECK(first->longest == 9ms && first->average == 3'050us);
    CHECK(first->steps[1] == 1ms && first->steps[3] == 1'050us);
    for (std::uint32_t frame = 1; frame < GenerationTiming::window; ++frame)
        CHECK(!timing.measured({ 1ms, 1ms, 1ms, 1ms }));
    const auto second = timing.measured({ 1ms, 1ms, 1ms, 1ms });
    CHECK(second && second->longest == 4ms && second->average == 4ms);
}

TEST(playout_reports_the_longest_wait_between_arrivals_once)
{
    PlayoutSchedule schedule(*PlayoutSchedule::Rhythm::create(60, 120, true), 8'333us);
    const Clock::time_point start{ 1s };
    schedule.arrived(start);
    schedule.arrived(start + 16ms);
    schedule.arrived(start + 60ms);
    CHECK_EQ(schedule.totals().arrived, 3u);
    CHECK(schedule.takeLongestGap() == 44ms);
    CHECK(schedule.takeLongestGap() == 0ms);
}

TEST(screen_delay_counts_from_decoding_to_the_real_frame_and_ignores_pauses)
{
    akira::play::ScreenDelay delay;
    const Clock::time_point start{ 1s };
    delay.shown(start);
    CHECK_EQ(delay.milliseconds(), 0.0F);
    delay.taken(start);
    delay.shown(start + 40ms);
    delay.shown(start + 80ms);
    CHECK_EQ(delay.milliseconds(), 40.0F);
    delay.taken(start);
    delay.shown(start + 5s);
    CHECK_EQ(delay.milliseconds(), 40.0F);
}

TEST(playout_holds_each_picture_for_the_same_number_of_refreshes)
{
    for (const auto& [betweens, held] : { std::pair{ 1u, 2 }, std::pair{ 3u, 1 } })
    {
        PlayoutSchedule schedule(*PlayoutSchedule::Rhythm::create(30, 120, betweens), 8'333us);
        Clock::time_point now{ 1s };
        int sinceChange = 0;
        int changes = 0;
        for (int refresh = 0; refresh < 240; ++refresh)
        {
            if (refresh % 4 == 0)
                schedule.arrived(now);
            now += 8'333us;
            const PlayoutSchedule::Turn turn = schedule.refreshed(now);
            ++sinceChange;
            if (turn.show == Show::nothingNew)
                continue;
            if (turn.show == Show::generated)
                CHECK(turn.step < betweens);
            if (changes++ > 0)
                CHECK_EQ(sinceChange, held);
            sinceChange = 0;
        }
        CHECK(changes > 100);
    }
}
