#pragma once

#include <cstdint>
#include <optional>

#include <libchiaking/play_types.hpp>

namespace akira::play::share {

enum class GuestId : std::uint32_t {};

enum class GuestStep { Connecting, Waiting, Seating, Playing };

struct GuestSummary {
    GuestId id{};
    GuestStep step = GuestStep::Connecting;
    std::optional<libchiaking::controllers::SeatNumber> seat;

    friend bool operator==(const GuestSummary&, const GuestSummary&) = default;
};

}
