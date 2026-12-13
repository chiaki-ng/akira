#include "art/library.hpp"

#include <span>
#include <utility>

#include "app/ui_dispatcher.hpp"
#include "log/log.hpp"
#include "util/http.hpp"
#include "util/http_pool.hpp"

namespace akira::art {

Library::Library(HttpPool& http, app::UiDispatcher& dispatcher)
    : http(http)
    , dispatcher(dispatcher)
{
}

void Library::fetch(const Address& address, Delivery done)
{
    if (address.empty())
    {
        dispatcher.runOnWorker([done = std::move(done)] {
            if (done)
                done(std::nullopt);
        });
        return;
    }
    const std::string& url = address.url();
    const Kind kind = address.kind();
    {
        std::lock_guard<std::mutex> lock(mutex);
        auto [entry, first] = waiting.try_emplace(url, Waiting{ .kind = kind, .deliveries = {} });
        if (done)
            entry->second.deliveries.push_back(std::move(done));
        if (!first)
            return;
    }
    http.submit([this, url, kind](HttpSession& session) { download(session, url, kind); });
}

void Library::clear(Kind kind)
{
    store.clear(kind);
}

void Library::download(HttpSession& session, const std::string& url, Kind kind)
{
    if (auto found = store.find(url))
    {
        deliver(url, std::move(found));
        return;
    }
    std::optional<Bytes> fetched = downloaded(session, url, kind);
    if (fetched)
        store.keep(kind, url, *fetched);
    deliver(url, std::move(fetched));
}

auto Library::downloaded(HttpSession& session, const std::string& url, Kind kind) -> std::optional<Bytes>
{
    const std::size_t limit = Store::itemLimit(kind);
    const HttpResponse response = session.get(url, "", timeoutSeconds);
    if (response.transportFailed())
    {
        log::warning("[ART] {} failed: {}", url, response.error);
        return std::nullopt;
    }
    if (response.status != 200)
    {
        log::warning("[ART] {} returned HTTP {}", url, response.status);
        return std::nullopt;
    }
    if (response.body.empty() || response.body.size() > limit)
    {
        log::warning("[ART] {} is {} bytes, outside 1..{}", url, response.body.size(), limit);
        return std::nullopt;
    }
    const std::span<const std::byte> body = std::as_bytes(std::span(response.body));
    return Bytes(body.begin(), body.end());
}

void Library::deliver(const std::string& url, std::optional<Bytes> bytes)
{
    std::vector<Delivery> waiters;
    {
        std::lock_guard<std::mutex> lock(mutex);
        auto entry = waiting.find(url);
        if (entry == waiting.end())
            return;
        waiters = std::move(entry->second.deliveries);
        waiting.erase(entry);
    }
    if (waiters.empty())
        return;
    dispatcher.runOnWorker([waiters = std::move(waiters), bytes = std::move(bytes)] {
        for (const Delivery& waiter : waiters)
            waiter(bytes);
    });
}

}
