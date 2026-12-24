#pragma once

#include <chrono>
#include <memory>
#include <optional>
#include <span>

#include <libchiaking/platform/platform.hpp>

#include "play/share/address_finder.hpp"
#include "play/share/door_line.hpp"
#include "play/share/environment.hpp"
#include "play/share/guest_flow.hpp"
#include "play/share/invitation.hpp"
#include "play/share/note.hpp"
#include "play/share/session_cipher.hpp"

namespace akira::play::share {

class DoorCaller {
public:
    using Time = GuestFlow::Time;

    static auto open(Environment environment, Invitation invitation) -> std::unique_ptr<DoorCaller>;

    DoorCaller(Environment environment, Invitation invitation, const Nonce& nonce,
        std::unique_ptr<libchiaking::platform::UdpSocket> socket, std::unique_ptr<libchiaking::platform::Poller> poller);

    ~DoorCaller();

    DoorCaller(const DoorCaller&) = delete;
    DoorCaller& operator=(const DoorCaller&) = delete;

    auto line() const -> const std::shared_ptr<DoorLine>& { return side; }
    void prepare();
    auto ownAddress() const -> std::optional<AddressFinder::Endpoint>;
    [[nodiscard]] auto exchange(GuestFlow& flow, const Note& mine) -> std::optional<Note>;
    [[nodiscard]] auto wait(std::chrono::milliseconds longest, const libchiaking::platform::StopToken& stop) -> bool;

private:
    static constexpr std::chrono::milliseconds repeatInterval{ 250 };

    auto now() const -> Time;
    void findAddress(GuestFlow& flow);
    void speak(GuestFlow& flow, const Note& mine);
    void handle(GuestFlow& flow, std::span<const std::byte> datagram, const AddressFinder::Endpoint& from);
    void accept(GuestFlow& flow, const Challenge& challenge, const AddressFinder::Endpoint& from);
    void transmit(std::span<const std::byte> datagram);
    void noteOwnPort();

    Environment environment;
    Invitation invitation;
    Nonce nonce;
    std::unique_ptr<libchiaking::platform::UdpSocket> socket;
    std::unique_ptr<libchiaking::platform::Poller> poller;
    std::shared_ptr<DoorLine> side;
    std::optional<AddressFinder::Endpoint> moved;
    std::optional<std::uint16_t> ownPort;
    std::optional<AddressFinder> finder;
    std::optional<SessionCipher> cipher;
    std::optional<Note> heard;
    std::optional<Time> spoke;
};

}
