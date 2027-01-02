#pragma once

#include <cstddef>
#include <cstdint>

namespace akira::play {

struct Advance {
    std::size_t discarded = 0;
};

struct BetweenStep {
    std::uint32_t index = 0;
    std::uint32_t count = 1;
};

struct Playout {
    std::uint32_t sourceRate = 60;
    bool paced = false;
    std::uint32_t mostBetweens = 0;
};

}
