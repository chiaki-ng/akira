#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <stop_token>

namespace akira::app {

class UiDispatcher {
public:
    class Repeating {
    public:
        virtual ~Repeating() = default;
    };

    virtual ~UiDispatcher() = default;

    virtual void post(std::function<void()> work) = 0;
    virtual void postAfter(std::chrono::milliseconds delay, std::function<void()> work) = 0;
    virtual void runOnWorker(std::function<void()> work) = 0;
    virtual void runOnWorker(std::function<void(std::stop_token)> work) = 0;
    virtual auto repeatEvery(std::chrono::milliseconds interval, std::function<void()> work)
        -> std::unique_ptr<Repeating> = 0;

    void postWhile(std::shared_ptr<std::atomic<bool>> alive, std::function<void()> work)
    {
        post([alive = std::move(alive), work = std::move(work)] {
            if (alive->load())
                work();
        });
    }
};

}
