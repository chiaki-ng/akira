#include "play/share/door_line.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace akira::play::share {

void DoorLine::Mailbox::put(const Endpoint& source, std::span<const std::byte> payload)
{
    const std::lock_guard lock(mutex);
    if (letters.size() < mostLetters)
        letters.push_back(Letter{ .source = source, .payload = { payload.begin(), payload.end() } });
}

auto DoorLine::Mailbox::take(std::span<std::byte> buffer) -> std::optional<libchiaking::platform::UdpReceiveResult>
{
    const std::lock_guard lock(mutex);
    if (letters.empty())
        return std::nullopt;
    const Letter letter = std::move(letters.front());
    letters.pop_front();
    const std::size_t size = std::min(buffer.size(), letter.payload.size());
    std::ranges::copy(std::span(letter.payload).first(size), buffer.begin());
    return libchiaking::platform::UdpReceiveResult{ .size = size, .source = letter.source, .traffic_class = std::nullopt };
}

auto DoorLine::Mailbox::empty() const -> bool
{
    const std::lock_guard lock(mutex);
    return letters.empty();
}

DoorLine::DoorLine(const Address& own)
    : own(own)
{
}

auto DoorLine::hostAddress() -> Address
{
    return Address::ipv4({ 198, 18, 0, 1 });
}

auto DoorLine::guestAddress(const Nonce& guest) -> Address
{
    return Address::ipv4({ 198, 19, std::to_integer<std::uint8_t>(guest[0]), std::to_integer<std::uint8_t>(guest[1]) });
}

auto DoorLine::widen(libchiaking::platform::UdpSocket& socket) -> bool
{
    const auto current = socket.receive_buffer_size();
    const std::size_t kept = current ? *current : 0;
    for (std::size_t size = largestReceiveBuffer; size > kept && size >= smallestReceiveBuffer; size /= 2)
    {
        if (socket.set_receive_buffer_size(size))
            return true;
    }
    return kept >= smallestReceiveBuffer;
}

void DoorLine::connect(const Address& peer, Carrier carrier)
{
    const std::lock_guard lock(peersMutex);
    peers.insert_or_assign(peer.ipv4_number(), std::move(carrier));
}

void DoorLine::disconnect(const Address& peer)
{
    const std::lock_guard lock(peersMutex);
    peers.erase(peer.ipv4_number());
}

void DoorLine::hangUp()
{
    const std::lock_guard lock(peersMutex);
    peers.clear();
}

void DoorLine::deliver(const Address& from, const Carried& carried)
{
    const std::lock_guard lock(portsMutex);
    const auto port = ports.find(carried.to);
    if (port == ports.end())
        return;
    port->second->put(Endpoint{ .address = from, .port = carried.from }, carried.payload);
    for (Listener* listener : listeners)
        listener->lineRang();
}

auto DoorLine::open(std::uint16_t wanted, std::shared_ptr<Mailbox> mailbox) -> std::optional<std::uint16_t>
{
    const std::lock_guard lock(portsMutex);
    if (wanted != 0)
        return ports.try_emplace(wanted, std::move(mailbox)).second ? std::optional(wanted) : std::nullopt;
    for (std::uint32_t port = firstFreePort; port <= std::numeric_limits<std::uint16_t>::max(); ++port)
        if (ports.try_emplace(static_cast<std::uint16_t>(port), mailbox).second)
            return static_cast<std::uint16_t>(port);
    return std::nullopt;
}

void DoorLine::close(std::uint16_t port)
{
    const std::lock_guard lock(portsMutex);
    ports.erase(port);
}

auto DoorLine::send(std::uint16_t from, const Endpoint& to, std::span<const std::byte> payload) -> bool
{
    if (!to.address.is_ipv4())
        return false;
    const std::lock_guard lock(peersMutex);
    const auto peer = peers.find(to.address.ipv4_number());
    return peer != peers.end() && peer->second(Datagram::encode(Carried{ .to = to.port, .from = from, .payload = payload }));
}

void DoorLine::listen(Listener& listener)
{
    const std::lock_guard lock(portsMutex);
    listeners.push_back(&listener);
}

void DoorLine::ignore(Listener& listener)
{
    const std::lock_guard lock(portsMutex);
    std::erase(listeners, &listener);
}

}
