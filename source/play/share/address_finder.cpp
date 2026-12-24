#include "play/share/address_finder.hpp"

#include <algorithm>

#include "play/share/host_address.hpp"

namespace akira::play::share {

namespace platform = libchiaking::platform;

AddressFinder::AddressFinder(const Environment& environment, const std::vector<Endpoint>& servers, Time now)
    : began(now)
{
    for (const Endpoint& endpoint : servers)
        this->servers.push_back(Server{ .endpoint = endpoint, .query = Query::create(environment.crypto, environment.random) });
}

auto AddressFinder::resolve(const Environment& environment) -> std::vector<Endpoint>
{
    std::vector<Endpoint> resolved;
    for (const std::string& server : environment.stunServers)
    {
        if (resolved.size() == mostServers)
            break;
        const auto colon = server.rfind(':');
        if (colon == std::string::npos)
            continue;
        const auto found = environment.network().dns().resolve(server.substr(0, colon), server.substr(colon + 1));
        const auto port = HostAddress::port(std::string_view(server).substr(colon + 1));
        if (!found || !port)
            continue;
        const auto usable = std::ranges::find_if(*found, &platform::IpAddress::is_ipv4);
        if (usable != found->end())
            resolved.push_back(Endpoint{ .address = *usable, .port = *port });
    }
    return resolved;
}

void AddressFinder::ask(platform::UdpSocket& socket, const Environment& environment, Time now)
{
    for (Server& server : servers)
    {
        const Time wait = server.answered ? Time(refreshInterval) : Time(repeatInterval);
        if (server.asked && now - *server.asked < wait)
            continue;
        if (server.answered || !server.query)
            server.query = Query::create(environment.crypto, environment.random);
        server.answered = false;
        server.asked = now;
        if (server.query)
            static_cast<void>(socket.send_to(server.query->request(), server.endpoint));
    }
}

auto AddressFinder::hear(std::span<const std::byte> datagram, const Endpoint& source) -> bool
{
    const auto server = std::ranges::find(servers, source, &Server::endpoint);
    if (server == servers.end())
        return false;
    if (const auto seen = server->query ? server->query->answer(datagram) : std::nullopt)
    {
        server->seen = *seen;
        server->answered = true;
    }
    return true;
}

auto AddressFinder::found() const -> std::optional<Endpoint>
{
    const auto server = std::ranges::find_if(servers, [](const Server& each) { return each.seen.has_value(); });
    return server == servers.end() ? std::nullopt : server->seen;
}

auto AddressFinder::portsDiffer() const -> bool
{
    const std::optional<Endpoint> first = found();
    return std::ranges::any_of(servers, [&first](const Server& each) { return each.seen && each.seen != first; });
}

}
