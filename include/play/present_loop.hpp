#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <limits>
#include <mutex>
#include <optional>
#include <stop_token>
#include <thread>

#include "play/playout.hpp"
#include "play/playout_schedule.hpp"
#include "play/present_timing.hpp"
#include "play/refresh_source.hpp"

namespace akira::play {

class PresentLoop {
public:
    using Clock = PresentTiming::Clock;

    struct Pacing {
        std::uint32_t liveInterval = 0;
        std::uint32_t pausedInterval = 1;
        std::chrono::milliseconds sceneWait{ 100 };
        std::chrono::milliseconds stallRepaint{ 250 };
    };

    enum class Scene { Fresh, Quiet, Absent };

    struct Presented {
        Clock::time_point submitted;
        Clock::time_point presented;
    };

    class Target {
    public:
        static constexpr std::size_t allButNewest = std::numeric_limits<std::size_t>::max();

        virtual ~Target() = default;

        [[nodiscard]] virtual auto present(PresentTiming::Kind kind, PresentTiming& timing)
            -> std::expected<Presented, PresentTiming::Miss> = 0;
        virtual void swapInterval(std::uint32_t interval) = 0;
        virtual auto awaitScene(std::chrono::milliseconds limit) -> Scene = 0;
        virtual void advance(const Advance& advance) = 0;
        virtual void forget() = 0;
        virtual void enterPacingThread() {}
        virtual void choose(std::optional<BetweenStep> between) { static_cast<void>(between); }
        virtual void prepareNext(std::uint32_t betweens) { static_cast<void>(betweens); }
    };

    PresentLoop(Target& target, Pacing pacing);
    PresentLoop(Target& target, Pacing pacing, const Playout& playout, RefreshSource& refreshes);
    ~PresentLoop();

    PresentLoop(const PresentLoop&) = delete;
    PresentLoop& operator=(const PresentLoop&) = delete;

    void frameReady();
    void paused(bool paused);
    void sourceRate(std::uint32_t rate) { offeredRate.store(rate, std::memory_order_relaxed); }
    void serialized(std::function<void()> work);
    void stop();
    auto totals() const -> PresentTiming::Totals;

private:
    void present(PresentTiming::Kind kind, std::unique_lock<std::mutex>& held);
    void repaint(std::stop_token stop);
    void repaintWhenStale(std::stop_token stop, std::unique_lock<std::mutex>& lock);
    void pace(std::stop_token stop);
    void refreshed(Clock::time_point now);
    void followRate();
    void reportPacing(Clock::time_point now);
    [[nodiscard]] auto followScenes(std::stop_token stop, std::unique_lock<std::mutex>& lock) -> bool;

    Target& target;
    Pacing pacing;
    mutable std::mutex mutex;
    std::condition_variable_any wake;
    PresentTiming timing;
    std::optional<std::uint32_t> appliedInterval;
    std::optional<Clock::time_point> lastPresent;
    std::atomic<bool> held{ false };
    std::atomic<std::uint64_t> nudges{ 0 };
    std::atomic<std::thread::id> presenting{};
    Playout playout;
    RefreshSource* refreshes = nullptr;
    mutable std::mutex scheduleMutex;
    std::optional<PlayoutSchedule> schedule;
    std::atomic<std::uint32_t> offeredRate{ 0 };
    std::uint32_t scheduledSource = 0;
    std::uint32_t scheduledRate = 0;
    PlayoutSchedule::Totals reported;
    std::optional<Clock::time_point> lastReport;
    std::jthread repainter;
};

}
