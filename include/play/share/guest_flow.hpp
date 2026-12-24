#pragma once

#include <chrono>
#include <optional>

#include <libchiaking/kakusan_types.hpp>

#include "play/share/datagram.hpp"

namespace akira::play::share {

class GuestFlow {
public:
    using Time = std::chrono::microseconds;
    using Progress = libchiaking::kakusan::Progress;

    enum class Phase { Reaching, Knocking, Connecting, Waiting, Playing, Ended };
    enum class Ending { Unreachable, WrongCode, Full, HostStopped, HostLost, SeatRefused, ClocksDiffer, NoAddress, HolepunchFailed, NoPath, Failed };

    static constexpr std::chrono::seconds reachLimit{ 20 };
    static constexpr std::chrono::seconds knockLimit{ 20 };
    static constexpr std::chrono::seconds connectLimit{ 50 };

    static constexpr std::chrono::minutes remoteLimit{ 10 };

    explicit GuestFlow(Time now, bool remote = false);

    auto phase() const -> Phase { return current; }
    auto ending() const -> std::optional<Ending> { return ended; }
    auto exchanging() const -> bool { return current == Phase::Knocking || current == Phase::Connecting; }

    [[nodiscard]] auto challenged(Time now) -> bool;
    [[nodiscard]] auto invited(Time now) -> bool;
    void progressed(Progress progress);
    void refused(Refusal reason);
    void end(Ending reason);
    void tick(Time now);

private:
    Phase current = Phase::Reaching;
    std::optional<Ending> ended;
    Time since;
    bool remote;
};

}
