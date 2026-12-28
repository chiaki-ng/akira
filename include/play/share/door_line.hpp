#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

#include <libchiaking/platform/platform.hpp>

#include "play/share/datagram.hpp"

namespace akira::play::share {

class DoorLine {
public:
    using Address = libchiaking::platform::IpAddress;
    using Endpoint = libchiaking::platform::SocketEndpoint;

    using Carrier = std::function<bool(std::span<const std::byte>)>;

    class Listener {
    public:
        virtual ~Listener() = default;
        virtual void lineRang() noexcept = 0;
    };

    class Mailbox {
    public:
        void put(const Endpoint& source, std::span<const std::byte> payload);
        [[nodiscard]] auto take(std::span<std::byte> buffer) -> std::optional<libchiaking::platform::UdpReceiveResult>;
        auto empty() const -> bool;

    private:
        struct Letter {
            Endpoint source;
            std::vector<std::byte> payload;
        };

        static constexpr std::size_t mostLetters = 2048;

        mutable std::mutex mutex;
        std::deque<Letter> letters;
    };

    explicit DoorLine(const Address& own);

    static auto hostAddress() -> Address;
    static auto guestAddress(const Nonce& guest) -> Address;
    [[nodiscard]] static auto widen(libchiaking::platform::UdpSocket& socket) -> bool;

    auto address() const -> const Address& { return own; }

    void connect(const Address& peer, Carrier carrier);
    void disconnect(const Address& peer);
    void hangUp();
    void deliver(const Address& from, const Carried& carried);

    [[nodiscard]] auto open(std::uint16_t wanted, std::shared_ptr<Mailbox> mailbox) -> std::optional<std::uint16_t>;
    void close(std::uint16_t port);
    [[nodiscard]] auto send(std::uint16_t from, const Endpoint& to, std::span<const std::byte> payload) -> bool;

    void listen(Listener& listener);
    void ignore(Listener& listener);

private:
    static constexpr std::uint16_t firstFreePort = 49152;
    static constexpr std::size_t largestReceiveBuffer = 1024 * 1024;
    static constexpr std::size_t smallestReceiveBuffer = 64 * 1024;

    Address own;
    std::mutex peersMutex;
    std::map<std::uint32_t, Carrier> peers;
    std::mutex portsMutex;
    std::map<std::uint16_t, std::shared_ptr<Mailbox>> ports;
    std::vector<Listener*> listeners;
};

}
