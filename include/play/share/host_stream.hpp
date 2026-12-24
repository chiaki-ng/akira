#pragma once

#include <cstdint>

#include <libchiaking/play_types.hpp>

namespace akira::play::share {

struct HostStream {
    bool ps5 = true;
    bool hevc = false;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    libchiaking::media::StreamDescription description;
};

}
