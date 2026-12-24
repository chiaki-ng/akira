#include "network/router_ports.hpp"

#include <utility>

#include "log/log.hpp"
#include "network/public_address.hpp"

namespace akira::network {

namespace platform = libchiaking::platform;

RouterPorts::RouterPorts(platform::GatewayProvider* gateway, platform::ThreadingProvider& threading, std::uint16_t door,
    std::uint16_t guests)
    : gateway(gateway)
    , door(door)
    , guests(guests)
{
    auto started = platform::Thread::start(threading, "router-ports", platform::ThreadRole::unspecified,
        [this](const platform::StopToken& stop) { settle(open(stop)); });
    if (started)
        thread = std::move(started).value();
    else
        settle(Refusal::NoRouter);
}

RouterPorts::~RouterPorts()
{
    thread = platform::Thread{};
}

auto RouterPorts::state() const -> State
{
    const std::lock_guard lock(mutex);
    return current;
}

void RouterPorts::settle(State reached)
{
    const std::lock_guard lock(mutex);
    current = std::move(reached);
}

auto RouterPorts::map(std::uint16_t port, const platform::StopToken& stop) -> Mapped
{
    Mapped mapped = session->map_udp_from(port, port, stop);
    for (std::uint16_t attempt = 1; attempt < attempts && !mapped && mapped.error() == platform::GatewayError::network; ++attempt)
        mapped = session->map_udp_from(port, static_cast<std::uint16_t>(port + attempt * attemptStep), stop);
    return mapped;
}

auto RouterPorts::open(const platform::StopToken& stop) -> State
{
    if (!gateway)
    {
        log::info("[SHARE] this build cannot ask the router for ports");
        return Refusal::NoRouter;
    }
    auto found = gateway->discover(stop);
    if (!found)
    {
        log::info("[SHARE] no router offered to open ports: {}", static_cast<int>(found.error()));
        return Refusal::NoRouter;
    }
    session = std::move(found).value();
    const Mapped mapped = map(door, stop);
    if (!mapped)
    {
        log::info("[SHARE] the router declined to open port {}: {}", door, static_cast<int>(mapped.error()));
        return mapped.error() == platform::GatewayError::invalid_response ? Refusal::SharedAddress : Refusal::Declined;
    }
    if (!PublicAddress::reachable(mapped->address))
    {
        log::info("[SHARE] the router opened port {} but has no public address", door);
        return Refusal::SharedAddress;
    }
    Opened opened{ .door = *mapped, .guests = {} };
    for (std::uint16_t guest = 1; guest <= guests && !stop.stop_requested(); ++guest)
    {
        const auto port = static_cast<std::uint16_t>(door + guest);
        if (const Mapped seen = map(port, stop))
            opened.guests.push_back({ .local = port, .seen = *seen });
        else
            log::warning("[SHARE] the router declined to open port {}: {}", port, static_cast<int>(seen.error()));
    }
    log::info("[SHARE] the router opened port {} and {} for guests", mapped->port, opened.guests.size());
    return opened;
}

}
