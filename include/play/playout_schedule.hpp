#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <utility>

namespace akira::play {

class PlayoutSchedule {
public:
    using Clock = std::chrono::steady_clock;

    static constexpr std::size_t leastRoom = 2;
    static constexpr Clock::duration longestReserve = std::chrono::milliseconds{ 52 };
    static constexpr Clock::duration calmBeforeEasing = std::chrono::seconds{ 3 };
    static constexpr Clock::duration generationTime = std::chrono::milliseconds{ 8 };

    class Rhythm {
    public:
        [[nodiscard]] static auto create(std::uint32_t sourceRate, std::uint32_t refreshRate, std::uint32_t mostBetweens)
            -> std::optional<Rhythm>;

        auto refreshes() const -> std::uint32_t { return perFrame; }
        auto generates() const -> bool { return generated > 0; }
        auto betweens() const -> std::uint32_t { return generated; }
        auto refreshesPerStep() const -> std::uint32_t { return generates() ? perFrame / (generated + 1) : 1; }
        auto realAt() const -> std::uint32_t { return generated * refreshesPerStep(); }

    private:
        Rhythm(std::uint32_t perFrame, std::uint32_t generated);

        std::uint32_t perFrame;
        std::uint32_t generated;
    };

    enum class Show : std::uint8_t {
        nothingNew,
        generated,
        real,
    };

    struct Turn {
        Show show = Show::nothingNew;
        std::uint32_t step = 0;
        std::size_t discard = 0;
        bool advance = false;
    };

    struct Totals {
        std::uint64_t arrived = 0;
        std::uint64_t starved = 0;
        std::uint64_t eased = 0;
        std::uint64_t discarded = 0;
    };

    PlayoutSchedule(Rhythm rhythm, Clock::duration refreshPeriod);

    void arrived(Clock::time_point now);
    [[nodiscard]] auto refreshed(Clock::time_point now) -> Turn;
    void reset();

    auto waiting() const -> std::size_t { return arrivals.size(); }
    auto totals() const -> Totals { return counted; }
    auto takeLongestGap() -> Clock::duration { return std::exchange(longestGap, Clock::duration::zero()); }
    auto betweens() const -> std::uint32_t { return rhythm.betweens(); }

private:
    static auto leadFor(const Rhythm& rhythm, Clock::duration period) -> Clock::duration;
    void starve(Clock::time_point now);
    auto take(Clock::time_point now) -> Turn;
    static auto roomFor(const Rhythm& rhythm, Clock::duration period) -> std::size_t;
    [[nodiscard]] auto easing(Clock::time_point now) -> bool;
    auto showing() const -> Show;

    Rhythm rhythm;
    Clock::duration period;
    Clock::duration lead;
    std::size_t room;
    std::deque<Clock::time_point> arrivals;
    std::uint32_t position = 0;
    bool started = false;
    Clock::time_point calmSince{};
    std::optional<Clock::duration> leastWait;
    Totals counted;
    std::optional<Clock::time_point> lastArrival;
    Clock::duration longestGap{};
};

}
