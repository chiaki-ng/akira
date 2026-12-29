#pragma once

#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <libchiaking/platform/platform.hpp>

#include "play/share/address_finder.hpp"
#include "play/share/door_line.hpp"
#include "play/share/environment.hpp"
#include "play/share/holepunch.hpp"
#include "play/share/invitation.hpp"
#include "play/share/reception.hpp"
#include "play/share/session_cipher.hpp"

namespace akira::play::share {

class DoorKeeper {
    struct Private {
        explicit Private() = default;
    };

    using Sockets = std::vector<std::unique_ptr<libchiaking::platform::UdpSocket>>;

public:
    enum class Failure { Random, Key, Socket, Port, Thread };

    static auto open(Environment environment, Reception& reception, const std::vector<libchiaking::platform::IpAddress>& places,
        std::uint16_t port = Datagram::port, std::shared_ptr<DoorLine> line = nullptr)
        -> std::expected<std::unique_ptr<DoorKeeper>, Failure>;

    DoorKeeper(Private, Environment environment, Reception& reception, JoinCode code, const Nonce& nonce, JoinKey key,
        Sockets sockets, std::unique_ptr<libchiaking::platform::Poller> poller,
        std::vector<AddressFinder::Endpoint> addressServers, std::shared_ptr<DoorLine> line);
    ~DoorKeeper();

    DoorKeeper(const DoorKeeper&) = delete;
    DoorKeeper& operator=(const DoorKeeper&) = delete;

    auto code() const -> std::string { return joinCode.shown(); }

    void findAddress();
    void call(const libchiaking::platform::SocketEndpoint& guest);
    void hangUp();
    auto holepunch() const -> std::optional<Holepunch>;

private:
    struct Place {
        std::size_t socket = 0;
        libchiaking::platform::SocketEndpoint endpoint;

        friend bool operator==(const Place&, const Place&) = default;
    };

    using Time = std::chrono::microseconds;

    struct Caller {
        Place place;
        Challenge challenge;
    };

    struct Visitor {
        Place place;
        SessionCipher cipher;
        GuestId guest;
        DoorLine::Address lined;
        Time heard;
    };

    struct Called {
        libchiaking::platform::SocketEndpoint guest;
        Time began;
        std::optional<Time> knocked;
    };

    static constexpr std::size_t mostCalled = 3;
    static constexpr std::chrono::milliseconds knockInterval{ 200 };
    static constexpr std::chrono::seconds callLimit{ 15 };
    static constexpr std::size_t mostCallers = 16;
    static constexpr std::size_t mostNonces = 256;
    static constexpr std::chrono::milliseconds pollWait{ 50 };
    static constexpr std::chrono::milliseconds errorWait{ 100 };
    static constexpr std::chrono::seconds silenceLimit{ 20 };

    auto now() const -> Time;
    void run(const libchiaking::platform::StopToken& stop);
    void punch();
    void reached(const libchiaking::platform::SocketEndpoint& guest);
    void receive(std::size_t socket);
    void handle(std::span<const std::byte> datagram, const Place& from);
    void answer(const Hello& hello, const Place& from);
    void unseal(const Sealed& sealed, const Place& from);
    void welcome(const Sealed& sealed, const Place& from);
    void carry(const Carried& carried, const Place& from);
    void part(const Visitor& visitor);
    void act(Visitor& visitor, const libchiaking::SecretBytes& plain);
    void refuse(const Nonce& guest, Refusal reason, const Place& to);
    void transmit(std::span<const std::byte> datagram, const Place& to);

    Environment environment;
    Reception& reception;
    JoinCode joinCode;
    Nonce hostNonce;
    JoinKey key;
    Sockets sockets;
    std::unique_ptr<libchiaking::platform::Poller> poller;
    std::vector<Caller> callers;
    std::vector<Visitor> visitors;
    std::vector<Nonce> spent;
    std::vector<AddressFinder::Endpoint> addressServers;
    mutable std::mutex punchMutex;
    std::optional<AddressFinder> finder;
    std::optional<std::uint16_t> ownPort;
    std::vector<Called> called;
    std::shared_ptr<DoorLine> line;
    Holepunch::Call lastCall = Holepunch::Call::None;
    libchiaking::platform::Thread thread;
};

}
