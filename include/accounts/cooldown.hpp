#pragma once

#include <chrono>
#include <cstdint>

namespace akira::accounts {

enum class ActionState {
    Ready,
    Busy,
    CoolingDown
};

struct ActionStatus {
    ActionState state = ActionState::Ready;
    int secondsRemaining = 0;
};

class Cooldown {
public:
    Cooldown(std::chrono::microseconds afterSuccess, std::chrono::microseconds afterFailure);

    void start(bool succeeded, std::uint64_t nowMicroseconds);
    auto status(bool busy, std::uint64_t nowMicroseconds) const -> ActionStatus;

private:
    std::chrono::microseconds afterSuccess;
    std::chrono::microseconds afterFailure;
    std::uint64_t readyAtMicroseconds = 0;
};

}
