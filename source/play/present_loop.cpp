#include "play/present_loop.hpp"

#include "log/log.hpp"

namespace akira::play {

PresentLoop::PresentLoop(Target& target, Pacing pacing)
    : target(target)
    , pacing(pacing)
    , repainter([this](std::stop_token stop) { repaint(stop); })
{
}

PresentLoop::PresentLoop(Target& target, Pacing pacing, const Playout& playout, RefreshSource& refreshes)
    : target(target)
    , pacing(pacing)
    , playout(playout)
    , refreshes(&refreshes)
    , repainter([this](std::stop_token stop) { this->playout.paced ? pace(stop) : repaint(stop); })
{
}

PresentLoop::~PresentLoop()
{
    stop();
}

void PresentLoop::stop()
{
    repainter.request_stop();
    wake.notify_all();
    if (repainter.joinable())
        repainter.join();
}

void PresentLoop::frameReady()
{
    {
        const std::scoped_lock scheduling(scheduleMutex);
        if (schedule)
        {
            schedule->arrived(Clock::now());
            return;
        }
    }
    target.advance(Advance{ .discarded = Target::allButNewest });
    std::unique_lock lock(mutex);
    present(PresentTiming::Kind::frame, lock);
}

void PresentLoop::paused(bool paused)
{
    held.store(paused, std::memory_order_release);
    {
        const std::scoped_lock scheduling(scheduleMutex);
        if (schedule)
        {
            schedule->reset();
            target.forget();
        }
    }
    nudges.fetch_add(1, std::memory_order_acq_rel);
    wake.notify_all();
}

void PresentLoop::serialized(std::function<void()> work)
{
    if (presenting.load(std::memory_order_acquire) == std::this_thread::get_id())
    {
        work();
        return;
    }
    const std::scoped_lock lock(mutex);
    work();
}

auto PresentLoop::totals() const -> PresentTiming::Totals
{
    const std::scoped_lock lock(mutex);
    return timing.totals();
}

void PresentLoop::present(PresentTiming::Kind kind, std::unique_lock<std::mutex>&)
{
    const Clock::time_point ready = Clock::now();
    const std::uint32_t wanted = held.load(std::memory_order_acquire) ? pacing.pausedInterval : pacing.liveInterval;
    if (appliedInterval != wanted)
    {
        target.swapInterval(wanted);
        timing.swapInterval(wanted);
        appliedInterval = wanted;
    }
    if (kind == PresentTiming::Kind::repaint)
        target.choose(std::nullopt);
    presenting.store(std::this_thread::get_id(), std::memory_order_release);
    const std::expected<Presented, PresentTiming::Miss> shown = target.present(kind, timing);
    presenting.store(std::thread::id{}, std::memory_order_release);
    if (!shown)
    {
        timing.missed(shown.error());
        return;
    }
    timing.presented(kind, PresentTiming::Stamps{ .ready = ready, .submitted = shown->submitted, .presented = shown->presented });
    lastPresent = shown->presented;
    if (const std::optional<std::string> line = timing.report(shown->presented))
        log::info("{}", *line);
}

void PresentLoop::repaint(std::stop_token stop)
{
    std::unique_lock lock(mutex);
    while (!stop.stop_requested())
        repaintWhenStale(stop, lock);
}

void PresentLoop::repaintWhenStale(std::stop_token stop, std::unique_lock<std::mutex>& lock)
{
    if (held.load(std::memory_order_acquire) && lastPresent && followScenes(stop, lock))
        return;
    const std::uint64_t seen = nudges.load(std::memory_order_acquire);
    static_cast<void>(wake.wait_for(lock, stop, pacing.stallRepaint,
        [this, seen] { return nudges.load(std::memory_order_acquire) != seen; }));
    if (stop.stop_requested() || !lastPresent || Clock::now() - *lastPresent < pacing.stallRepaint)
        return;
    present(PresentTiming::Kind::repaint, lock);
}

void PresentLoop::pace(std::stop_token stop)
{
    target.enterPacingThread();
    while (!stop.stop_requested())
    {
        if (held.load(std::memory_order_acquire))
        {
            std::unique_lock lock(mutex);
            repaintWhenStale(stop, lock);
            continue;
        }
        const Clock::time_point now = refreshes->awaitRefresh();
        followRate();
        if (!stop.stop_requested())
            refreshed(now);
    }
}

void PresentLoop::followRate()
{
    const std::uint32_t rate = refreshes->refreshRate();
    const std::uint32_t offered = offeredRate.load(std::memory_order_relaxed);
    const std::uint32_t source = offered > 0 ? offered : playout.sourceRate;
    if (rate == scheduledRate && source == scheduledSource)
        return;
    scheduledRate = rate;
    scheduledSource = source;
    reported = {};
    lastReport.reset();
    const std::scoped_lock scheduling(scheduleMutex);
    schedule.reset();
    target.forget();
    if (const auto rhythm = PlayoutSchedule::Rhythm::create(source, rate, playout.mostBetweens))
        schedule.emplace(*rhythm, std::chrono::duration_cast<Clock::duration>(std::chrono::seconds{ 1 }) / rate);
    log::info("[PACE] {} fps on a {} Hz screen: {}, {} generated between frames", source, rate,
        schedule ? "paced" : "shown on arrival", schedule ? schedule->betweens() : 0);
}

void PresentLoop::reportPacing(Clock::time_point now)
{
    if (!lastReport)
        lastReport = now;
    if (now - *lastReport < PresentTiming::window)
        return;
    lastReport = now;
    const PlayoutSchedule::Totals totals = schedule->totals();
    log::info("[PACE] {} frames arrived, longest gap {:.1f} ms; {} refreshes with none ready, {} dropped, {} eased; {} waiting",
        totals.arrived - reported.arrived,
        std::chrono::duration<double, std::milli>(schedule->takeLongestGap()).count(), totals.starved - reported.starved,
        totals.discarded - reported.discarded, totals.eased - reported.eased, schedule->waiting());
    reported = totals;
}

void PresentLoop::refreshed(Clock::time_point now)
{
    PlayoutSchedule::Turn turn;
    std::uint32_t betweens = 0;
    {
        const std::scoped_lock scheduling(scheduleMutex);
        if (schedule)
        {
            turn = schedule->refreshed(now);
            betweens = schedule->betweens();
            reportPacing(now);
        }
        if (turn.advance)
            target.advance(Advance{ .discarded = turn.discard });
    }
    std::unique_lock lock(mutex);
    if (turn.show != PlayoutSchedule::Show::nothingNew)
    {
        target.choose(turn.show == PlayoutSchedule::Show::generated
                ? std::optional{ BetweenStep{ .index = turn.step, .count = betweens } }
                : std::nullopt);
        present(PresentTiming::Kind::frame, lock);
    }
    else if (lastPresent && Clock::now() - *lastPresent >= pacing.stallRepaint)
        present(PresentTiming::Kind::repaint, lock);
    if (betweens > 0)
        target.prepareNext(betweens);
}

auto PresentLoop::followScenes(std::stop_token stop, std::unique_lock<std::mutex>& lock) -> bool
{
    lock.unlock();
    const Scene scene = target.awaitScene(pacing.sceneWait);
    lock.lock();
    if (scene == Scene::Absent)
        return false;
    if (scene == Scene::Fresh && !stop.stop_requested() && held.load(std::memory_order_acquire))
        present(PresentTiming::Kind::repaint, lock);
    return true;
}

}
