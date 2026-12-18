#include "accounts/cooldown.hpp"

namespace akira::accounts {

Cooldown::Cooldown(std::chrono::microseconds afterSuccess, std::chrono::microseconds afterFailure)
    : afterSuccess(afterSuccess)
    , afterFailure(afterFailure)
{
}

void Cooldown::start(bool succeeded, std::uint64_t nowMicroseconds)
{
    readyAtMicroseconds = nowMicroseconds + static_cast<std::uint64_t>((succeeded ? afterSuccess : afterFailure).count());
}

auto Cooldown::status(bool busy, std::uint64_t nowMicroseconds) const -> ActionStatus
{
    if (busy)
        return ActionStatus{ActionState::Busy, 0};
    if (nowMicroseconds >= readyAtMicroseconds)
        return ActionStatus{};
    const auto remaining = (readyAtMicroseconds - nowMicroseconds + 999'999) / 1'000'000;
    return ActionStatus{ActionState::CoolingDown, static_cast<int>(remaining)};
}

}
