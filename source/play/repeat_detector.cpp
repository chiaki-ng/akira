#include "play/repeat_detector.hpp"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <numeric>

namespace akira::play {

auto RepeatDetector::difference(std::span<const std::uint8_t> samples) const -> double
{
    const int total = std::transform_reduce(samples.begin(), samples.end(), previous.begin(), 0, std::plus{},
        [](std::uint8_t now, std::uint8_t before) { return std::abs(int{ now } - int{ before }); });
    return static_cast<double>(total) / static_cast<double>(samples.size());
}

auto RepeatDetector::sees(std::span<const std::uint8_t> samples) -> Picture
{
    if (samples.empty() || previous.size() != samples.size())
    {
        previous.assign(samples.begin(), samples.end());
        return Picture::fresh;
    }
    const double moved = difference(samples);
    const bool nearlySame = moved < mostRepeated && moved < movement * shareOfMovement && !lastRepeated;
    const bool repeated = moved < identical || nearlySame;
    if (!repeated)
        movement = moved;
    lastRepeated = repeated;
    previous.assign(samples.begin(), samples.end());
    recent.push_back(repeated);
    if (recent.size() > window)
        recent.pop_front();
    judge();
    return redundant(repeated) ? Picture::repeated : Picture::fresh;
}

auto RepeatDetector::redundant(bool repeated) -> bool
{
    const bool catchingUp = !repeated && copiesShown >= copiesBeforeCatchingUp;
    const bool due = !lastKept && (!repeated || skippedFresh || skipped >= longestSkip);
    const bool keep = half ? due || catchingUp : !repeated;
    if (keep)
        copiesShown = half && repeated && skippedFresh ? copiesShown + 1 : 0;
    skippedFresh = half && !keep && !repeated;
    skipped = keep ? 0 : skipped + 1;
    lastKept = keep;
    return !keep;
}

void RepeatDetector::judge()
{
    if (recent.size() < window)
        return;
    const auto fresh = static_cast<std::size_t>(std::ranges::count(recent, false));
    std::size_t freshPairs = 0;
    for (auto now = std::next(recent.begin()); now != recent.end(); ++now)
        freshPairs += !*now && !*std::prev(now) ? 1 : 0;
    if (half)
        half = freshPairs < pairsAtFullRate;
    else
        half = fresh >= fewestFresh && fresh <= mostFresh && freshPairs <= strayPairs;
}

}
