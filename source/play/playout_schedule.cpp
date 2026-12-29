#include "play/playout_schedule.hpp"

#include <algorithm>

namespace akira::play {

PlayoutSchedule::Rhythm::Rhythm(std::uint32_t perFrame, std::uint32_t generated)
    : perFrame(perFrame)
    , generated(generated)
{
}

auto PlayoutSchedule::Rhythm::create(std::uint32_t sourceRate, std::uint32_t refreshRate, std::uint32_t mostBetweens)
    -> std::optional<Rhythm>
{
    if (sourceRate == 0 || refreshRate < sourceRate || refreshRate % sourceRate != 0)
        return std::nullopt;
    const std::uint32_t perFrame = refreshRate / sourceRate;
    std::uint32_t generated = std::min(mostBetweens, perFrame - 1);
    while (perFrame % (generated + 1) != 0)
        --generated;
    return Rhythm{ perFrame, generated };
}

PlayoutSchedule::PlayoutSchedule(Rhythm rhythm, Clock::duration refreshPeriod)
    : rhythm(rhythm)
    , period(refreshPeriod)
    , lead(leadFor(rhythm, refreshPeriod))
    , room(roomFor(rhythm, refreshPeriod))
{
}

auto PlayoutSchedule::leadFor(const Rhythm& rhythm, Clock::duration period) -> Clock::duration
{
    if (!rhythm.generates())
        return Clock::duration::zero();
    return period * ((generationTime + period - Clock::duration{ 1 }) / period);
}

auto PlayoutSchedule::roomFor(const Rhythm& rhythm, Clock::duration period) -> std::size_t
{
    return std::max(leastRoom, static_cast<std::size_t>(longestReserve / (period * rhythm.refreshes())));
}

void PlayoutSchedule::arrived(Clock::time_point now)
{
    arrivals.push_back(now);
    ++counted.arrived;
    if (lastArrival)
        longestGap = std::max(longestGap, now - *lastArrival);
    lastArrival = now;
}

void PlayoutSchedule::reset()
{
    arrivals.clear();
    lastArrival.reset();
    position = 0;
    started = false;
    leastWait.reset();
}

auto PlayoutSchedule::showing() const -> Show
{
    if (position == rhythm.realAt())
        return Show::real;
    return position < rhythm.realAt() && position % rhythm.refreshesPerStep() == 0 ? Show::generated : Show::nothingNew;
}

auto PlayoutSchedule::refreshed(Clock::time_point now) -> Turn
{
    if (started && ++position < rhythm.refreshes())
        return Turn{ .show = showing(), .step = position / rhythm.refreshesPerStep() };
    position = rhythm.refreshes();
    const bool settling = !started && !arrivals.empty() && now - arrivals.front() < lead;
    if (arrivals.empty() || settling)
    {
        starve(now);
        return Turn{};
    }
    return take(now);
}

void PlayoutSchedule::starve(Clock::time_point now)
{
    if (!started)
        return;
    ++counted.starved;
    calmSince = now;
    leastWait.reset();
}

auto PlayoutSchedule::take(Clock::time_point now) -> Turn
{
    Turn turn{ .advance = true };
    if (arrivals.size() > room)
    {
        turn.discard = arrivals.size() - room;
        calmSince = now;
        leastWait.reset();
    }
    if (!started)
        calmSince = now;
    started = true;

    const Clock::duration wait = now - arrivals[turn.discard];
    leastWait = std::min(leastWait.value_or(wait), wait);
    position = 0;
    if (easing(now))
    {
        ++counted.eased;
        if (rhythm.refreshes() > 1)
            position = rhythm.refreshesPerStep();
        else if (turn.discard + 1 < arrivals.size())
            ++turn.discard;
    }
    counted.discarded += turn.discard;
    arrivals.erase(arrivals.begin(), arrivals.begin() + static_cast<std::ptrdiff_t>(turn.discard) + 1);
    turn.show = rhythm.generates() ? showing() : Show::real;
    turn.step = position / rhythm.refreshesPerStep();
    return turn;
}

auto PlayoutSchedule::easing(Clock::time_point now) -> bool
{
    if (now - calmSince < calmBeforeEasing)
        return false;
    const bool spare = leastWait && *leastWait > period * rhythm.refreshesPerStep() + period / 4;
    calmSince = now;
    leastWait.reset();
    return spare;
}

}
