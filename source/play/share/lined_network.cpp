#include "play/share/lined_network.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <optional>
#include <utility>

namespace akira::play::share {

namespace platform = libchiaking::platform;

class LinedNetwork::Socket final : public platform::UdpSocket {
public:
    Socket(const LinedNetwork& network, std::shared_ptr<DoorLine> line)
        : network(network)
        , line(std::move(line))
    {
    }

    ~Socket() override { hangUp(); }

    auto owner() const noexcept -> const platform::NetworkProvider& override { return network; }

    auto bind(const platform::SocketEndpoint& endpoint) -> Result<void> override
    {
        if (port || endpoint.address != line->address())
            return libchiaking::unexpected(platform::NetError::invalid_argument);
        port = line->open(endpoint.port, mailbox);
        if (!port)
            return libchiaking::unexpected(platform::NetError::address_in_use);
        return {};
    }

    auto send_to(std::span<const std::byte> datagram, const platform::SocketEndpoint& destination) -> Result<std::size_t> override
    {
        if (!port || !line->send(*port, destination, datagram))
            return libchiaking::unexpected(platform::NetError::network_unreachable);
        return datagram.size();
    }

    auto receive_from(std::span<std::byte> buffer) -> Result<platform::UdpReceiveResult> override
    {
        const auto taken = mailbox->take(buffer);
        if (!taken)
            return libchiaking::unexpected(platform::NetError::would_block);
        return *taken;
    }

    auto set_boolean_option(platform::SocketOption, bool) -> Result<void> override { return {}; }
    auto set_receive_buffer_size(std::size_t) -> Result<void> override { return {}; }

    auto local_endpoint() -> Result<platform::SocketEndpoint> override
    {
        return platform::SocketEndpoint{ .address = line->address(), .port = port.value_or(0) };
    }

    auto close() -> Result<void> override
    {
        hangUp();
        return {};
    }

    auto readable() const -> bool { return !mailbox->empty(); }

private:
    void hangUp()
    {
        if (const auto held = std::exchange(port, std::nullopt))
            line->close(*held);
    }

    const LinedNetwork& network;
    std::shared_ptr<DoorLine> line;
    std::shared_ptr<DoorLine::Mailbox> mailbox = std::make_shared<DoorLine::Mailbox>();
    std::optional<std::uint16_t> port;
};

class LinedNetwork::Poller final : public platform::Poller, private DoorLine::Listener {
public:
    Poller(const LinedNetwork& network, std::unique_ptr<platform::Poller> beneath)
        : network(network)
        , line(network.line)
        , beneath(std::move(beneath))
    {
        line->listen(*this);
    }

    ~Poller() override { line->ignore(*this); }

    auto owner() const noexcept -> const platform::NetworkProvider& override { return network; }

    auto wake() -> Result<void> override
    {
        asked.store(true, std::memory_order_release);
        return beneath->wake();
    }

    auto wait(std::span<const platform::PollRequest> requests, std::chrono::nanoseconds timeout, const platform::StopToken& stop)
        -> Result<platform::PollWaitResult> override
    {
        static constexpr std::chrono::nanoseconds longest = std::chrono::hours(1);
        std::vector<platform::PollRequest> outside;
        std::vector<Watched> watched;
        for (const platform::PollRequest& request : requests)
        {
            if (const auto* lined = dynamic_cast<const Socket*>(request.pollable))
                watched.push_back(Watched{ .socket = lined, .tag = request.tag });
            else
                outside.push_back(request);
        }
        const auto deadline = now() + std::chrono::ceil<std::chrono::microseconds>(
            std::clamp(timeout, std::chrono::nanoseconds::zero(), longest));
        while (true)
        {
            waiting.store(true, std::memory_order_release);
            const bool early = std::ranges::any_of(watched, [](const Watched& each) { return each.socket->readable(); });
            const auto left = early ? std::chrono::microseconds::zero()
                                    : std::max(deadline - now(), std::chrono::microseconds::zero());
            auto result = beneath->wait(outside, left, stop);
            waiting.store(false, std::memory_order_release);
            if (!result || result->stop_requested)
                return result;
            result->woke = asked.exchange(false, std::memory_order_acq_rel);
            for (const Watched& each : watched)
                if (each.socket->readable())
                    result->ready.push_back({ .tag = each.tag, .ready = platform::PollEvent::readable });
            if (result->woke || !result->ready.empty() || now() >= deadline)
                return result;
        }
    }

private:
    struct Watched {
        const Socket* socket;
        std::uint64_t tag;
    };

    void lineRang() noexcept override
    {
        if (waiting.exchange(false, std::memory_order_acq_rel))
            static_cast<void>(beneath->wake());
    }

    auto now() const -> std::chrono::microseconds
    {
        return std::chrono::microseconds(static_cast<std::int64_t>(network.clock.now_microseconds()));
    }

    const LinedNetwork& network;
    std::shared_ptr<DoorLine> line;
    std::unique_ptr<platform::Poller> beneath;
    std::atomic<bool> asked{ false };
    std::atomic<bool> waiting{ false };
};

LinedNetwork::LinedNetwork(const Environment& environment, std::shared_ptr<DoorLine> line)
    : lan(environment.lan)
    , chosen(environment.chosen)
    , clock(environment.clock)
    , line(std::move(line))
{
}

auto LinedNetwork::create_udp_socket(const platform::IpAddress& family) -> Result<std::unique_ptr<platform::UdpSocket>>
{
    if (family != line->address())
        return beneath().sockets().create_udp_socket(family);
    return std::unique_ptr<platform::UdpSocket>(std::make_unique<Socket>(*this, line));
}

auto LinedNetwork::create_tcp_socket(const platform::IpAddress& family) -> Result<std::unique_ptr<platform::TcpSocket>>
{
    return beneath().sockets().create_tcp_socket(family);
}

auto LinedNetwork::create_tcp_listener(const platform::IpAddress& family) -> Result<std::unique_ptr<platform::TcpListener>>
{
    return beneath().sockets().create_tcp_listener(family);
}

auto LinedNetwork::create_poller() -> Result<std::unique_ptr<platform::Poller>>
{
    auto made = beneath().pollers().create_poller();
    if (!made)
        return libchiaking::unexpected(made.error());
    return std::unique_ptr<platform::Poller>(std::make_unique<Poller>(*this, std::move(made).value()));
}

auto LinedNetwork::enumerate() -> Result<std::vector<platform::InterfaceInfo>>
{
    auto listed = beneath().interfaces().enumerate();
    std::vector<platform::InterfaceInfo> all;
    if (listed)
        all = std::move(listed).value();
    platform::InterfaceInfo own;
    own.name = "door";
    own.index = static_cast<std::uint32_t>(all.size() + 1);
    own.address = line->address();
    own.operational = true;
    own.lan_adapter = false;
    all.push_back(std::move(own));
    return all;
}

}
