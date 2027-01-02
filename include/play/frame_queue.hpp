#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <utility>

namespace akira::play {

template <typename Frame>
class FrameQueue {
public:
    using Clock = std::chrono::steady_clock;

    struct Arrival {
        Frame frame;
        Clock::time_point at;
    };

    void push(Frame frame)
    {
        const std::scoped_lock lock(mutex);
        waiting.push_back(Arrival{ .frame = std::move(frame), .at = Clock::now() });
    }

    void advance(std::size_t discarded)
    {
        const std::scoped_lock lock(mutex);
        if (waiting.empty())
            return;
        const std::size_t skipped = std::min(discarded, waiting.size() - 1);
        waiting.erase(waiting.begin(), waiting.begin() + static_cast<std::ptrdiff_t>(skipped));
        due = std::move(waiting.front());
        waiting.pop_front();
    }

    [[nodiscard]] auto take() -> std::optional<Arrival>
    {
        const std::scoped_lock lock(mutex);
        return std::exchange(due, std::nullopt);
    }

    [[nodiscard]] auto upcoming() const -> std::optional<Frame>
    {
        const std::scoped_lock lock(mutex);
        return waiting.empty() ? std::nullopt : std::optional<Frame>{ waiting.front().frame };
    }

    void clear()
    {
        const std::scoped_lock lock(mutex);
        waiting.clear();
        due.reset();
    }

private:
    mutable std::mutex mutex;
    std::deque<Arrival> waiting;
    std::optional<Arrival> due;
};

}
