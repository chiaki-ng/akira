#pragma once

#include <memory>
#include <vector>

#include <libchiaking/consoles_types.hpp>
#include <libchiaking/platform/platform.hpp>

#include "play/share/door_line.hpp"
#include "play/share/environment.hpp"

namespace akira::play::share {

class LinedNetwork final : public libchiaking::platform::NetworkProvider,
                           private libchiaking::platform::SocketProvider,
                           private libchiaking::platform::PollerProvider,
                           private libchiaking::platform::InterfacesProvider {
public:
    template <class Value>
    using Result = libchiaking::Expected<Value, libchiaking::platform::NetError>;

    LinedNetwork(const Environment& environment, std::shared_ptr<DoorLine> line);

    auto sockets() noexcept -> libchiaking::platform::SocketProvider& override { return *this; }
    auto pollers() noexcept -> libchiaking::platform::PollerProvider& override { return *this; }
    auto dns() noexcept -> libchiaking::platform::DnsProvider& override { return beneath().dns(); }
    auto interfaces() noexcept -> libchiaking::platform::InterfacesProvider& override { return *this; }
    auto capabilities() const noexcept -> libchiaking::platform::NetworkCapabilities override { return beneath().capabilities(); }

private:
    class Socket;
    class Poller;

    auto beneath() const noexcept -> libchiaking::platform::NetworkProvider& { return chosen.provider_or(lan); }

    auto create_udp_socket(const libchiaking::platform::IpAddress& family)
        -> Result<std::unique_ptr<libchiaking::platform::UdpSocket>> override;
    auto create_tcp_socket(const libchiaking::platform::IpAddress& family)
        -> Result<std::unique_ptr<libchiaking::platform::TcpSocket>> override;
    auto create_tcp_listener(const libchiaking::platform::IpAddress& family)
        -> Result<std::unique_ptr<libchiaking::platform::TcpListener>> override;
    auto create_poller() -> Result<std::unique_ptr<libchiaking::platform::Poller>> override;
    auto enumerate() -> Result<std::vector<libchiaking::platform::InterfaceInfo>> override;

    libchiaking::platform::NetworkProvider& lan;
    libchiaking::consoles::HomeNetwork chosen;
    const libchiaking::platform::ClockProvider& clock;
    std::shared_ptr<DoorLine> line;
};

}
