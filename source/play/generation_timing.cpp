#include "play/generation_timing.hpp"

#include <algorithm>
#include <functional>
#include <numeric>
#include <utility>

namespace akira::play {

auto GenerationTiming::measured(const Steps& steps) -> std::optional<Summary>
{
    std::ranges::transform(sums.steps, steps, sums.steps.begin(), std::plus{});
    const Cost whole = std::accumulate(steps.begin(), steps.end(), Cost{});
    sums.average += whole;
    sums.longest = std::max(sums.longest, whole);
    if (++seen < window)
        return std::nullopt;
    seen = 0;
    Summary summary = std::exchange(sums, Summary{});
    summary.average /= window;
    for (Cost& step : summary.steps)
        step /= window;
    return summary;
}

}
