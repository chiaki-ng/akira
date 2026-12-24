#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include <libchiaking/play_types.hpp>

#include "accounts/profile_id.hpp"

namespace akira::play {

enum class SeatPhase : uint8_t {
    Empty,
    Joining,
    Passcode,
    Playing,
    Failed
};

struct CouchSeat {
    SeatPhase phase = SeatPhase::Empty;
    std::optional<libchiaking::play::SeatRefusal> refusal;
    bool dropped = false;
    bool guest = false;
    std::string accountLabel;
    std::optional<accounts::ProfileId> profileId;
    std::optional<libchiaking::AccountId> account;
};

struct CouchProfileChoice {
    accounts::ProfileId profileId;
    std::string label;
    std::string accountId;
    std::string avatarUrl;
};

}
