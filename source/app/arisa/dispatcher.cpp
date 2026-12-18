#include "app/arisa/dispatcher.hpp"

#include <algorithm>
#include <utility>

namespace akira::app::arisa {

Dispatcher::Dispatcher(::arisa::runtime::Dispatcher root, ::arisa::async::FrameScheduler& timers,
    ::arisa::async::Executor& workers)
    : root(std::move(root))
    , timers(timers)
    , background(workers)
{
}

Dispatcher::~Dispatcher()
{
    timed.clear();
    background.drain();
}

void Dispatcher::post(std::function<void()> work)
{
    static_cast<void>(root.post(std::move(work)));
}

void Dispatcher::postAfter(std::chrono::milliseconds delay, std::function<void()> work)
{
    post([this, delay, work = std::move(work)]() mutable {
        timed.keep(timers.after(delay, [work = std::move(work)](std::stop_token stop) {
            if (!stop.stop_requested())
                work();
        }));
    });
}

void Dispatcher::runOnWorker(std::function<void()> work)
{
    background.submit([work = std::move(work)](std::stop_token) { work(); });
}

void Dispatcher::runOnWorker(std::function<void(std::stop_token)> work)
{
    background.submit(std::move(work));
}

void Dispatcher::drain()
{
    timed.clear();
    background.drain();
}

auto Dispatcher::repeatEvery(std::chrono::milliseconds interval, std::function<void()> work)
    -> std::unique_ptr<Repeating>
{
    return std::make_unique<Ticker>(*this, interval, std::move(work));
}

void Dispatcher::Jobs::keep(::arisa::async::Job job)
{
    std::lock_guard lock(mutex);
    std::erase_if(jobs, [](const ::arisa::async::Job& kept) { return kept.finished() || kept.dropped(); });
    jobs.push_back(std::move(job));
}

void Dispatcher::Jobs::clear()
{
    std::vector<::arisa::async::Job> released;
    {
        std::lock_guard lock(mutex);
        released.swap(jobs);
    }
}

Dispatcher::Workers::Workers(::arisa::async::Executor& executor)
    : executor(executor)
{
}

Dispatcher::Workers::~Workers()
{
    drain();
}

void Dispatcher::Workers::submit(std::function<void(std::stop_token)> work)
{
    {
        const std::scoped_lock lock(mutex);
        if (closed)
            return;
        ++flying;
    }
    ::arisa::async::Job job = executor.submit(Flight(*this, std::move(work)));
    const std::scoped_lock lock(mutex);
    std::erase_if(jobs, [](const ::arisa::async::Job& kept) { return kept.finished() || kept.dropped(); });
    if (!closed)
        jobs.push_back(std::move(job));
}

void Dispatcher::Workers::drain()
{
    std::vector<::arisa::async::Job> cancelled;
    {
        const std::scoped_lock lock(mutex);
        closed = true;
        cancelled.swap(jobs);
    }
    cancelled.clear();
    std::unique_lock lock(mutex);
    idle.wait(lock, [this] { return flying == 0; });
}

void Dispatcher::Workers::landed()
{
    const std::scoped_lock lock(mutex);
    if (--flying == 0)
        idle.notify_all();
}

Dispatcher::Workers::Flight::Flight(Workers& owner, std::function<void(std::stop_token)> work)
    : owner(&owner)
    , work(std::move(work))
{
}

Dispatcher::Workers::Flight::Flight(Flight&& other) noexcept
    : owner(std::exchange(other.owner, nullptr))
    , work(std::move(other.work))
{
}

Dispatcher::Workers::Flight::~Flight()
{
    work = nullptr;
    if (owner)
        owner->landed();
}

void Dispatcher::Workers::Flight::operator()(std::stop_token stop)
{
    work(std::move(stop));
}

Dispatcher::Ticker::Ticker(Dispatcher& dispatcher, std::chrono::milliseconds interval, std::function<void()> work)
    : state(std::make_shared<State>(interval, std::move(work)))
{
    schedule(dispatcher, state);
}

Dispatcher::Ticker::~Ticker()
{
    state->alive.store(false, std::memory_order_release);
}

void Dispatcher::Ticker::schedule(Dispatcher& dispatcher, std::shared_ptr<State> state)
{
    dispatcher.postAfter(state->interval, [&dispatcher, state] {
        if (!state->alive.load(std::memory_order_acquire))
            return;
        state->work();
        schedule(dispatcher, state);
    });
}

}
