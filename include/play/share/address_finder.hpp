#pragma once

#include <chrono>
#include <optional>
#include <span>
#include <vector>

#include <libchiaking/kakusan.hpp>
#include <libchiaking/platform/platform.hpp>

#include "play/share/environment.hpp"

namespace akira::play::share {

class AddressFinder {
public:
    using Time = std::chrono::microseconds;
    using Endpoint = libchiaking::platform::SocketEndpoint;

    static constexpr std::chrono::seconds patience{ 8 };

    AddressFinder(const Environment& environment, const std::vector<Endpoint>& servers, Time now);

    static auto resolve(const Environment& environment) -> std::vector<Endpoint>;

    void ask(libchiaking::platform::UdpSocket& socket, const Environment& environment, Time now);
    [[nodiscard]] auto hear(std::span<const std::byte> datagram, const Endpoint& source) -> bool;

    auto found() const -> std::optional<Endpoint>;
    auto portsDiffer() const -> bool;
    auto silent(Time now) const -> bool { return !found() && now - began >= patience; }

private:
    using Query = libchiaking::kakusan::AddressQuery;

    struct Server {
        Endpoint endpoint;
        std::optional<Query> query;
        std::optional<Endpoint> seen;
        std::optional<Time> asked;
        bool answered = false;
    };

    static constexpr std::size_t mostServers = 2;
    static constexpr std::chrono::milliseconds repeatInterval{ 500 };
    static constexpr std::chrono::seconds refreshInterval{ 5 };

    std::vector<Server> servers;
    Time began;
};

}
