#include "play/share/door_caller.hpp"

#include <array>
#include <utility>

#include "log/log.hpp"

namespace akira::play::share {

namespace platform = libchiaking::platform;

DoorCaller::DoorCaller(Environment environment, Invitation invitation, const Nonce& nonce,
    std::unique_ptr<platform::UdpSocket> socket, std::unique_ptr<platform::Poller> poller)
    : environment(std::move(environment))
    , invitation(std::move(invitation))
    , nonce(nonce)
    , socket(std::move(socket))
    , poller(std::move(poller))
    , side(std::make_shared<DoorLine>(DoorLine::guestAddress(nonce)))
{
}

DoorCaller::~DoorCaller()
{
    side->hangUp();
}

auto DoorCaller::open(Environment environment, Invitation invitation) -> std::unique_ptr<DoorCaller>
{
    auto socket = environment.network().sockets().create_udp_socket(invitation.host.address);
    auto poller = environment.network().pollers().create_poller();
    Nonce nonce{};
    if (!socket || !poller || !environment.random.fill_bytes(nonce))
    {
        log::error("[SHARE] the guest could not open its socket");
        return nullptr;
    }
    const platform::IpAddress source = environment.sourceFor(invitation.host.address);
    if (const auto bound = (*socket)->bind({ .address = source, .port = 0 }); !bound)
    {
        log::error("[SHARE] the guest could not bind its socket: {}", static_cast<int>(bound.error()));
        return nullptr;
    }
    if (!DoorLine::widen(**socket))
        log::warning("[SHARE] the guest kept its small receive buffer");
    return std::make_unique<DoorCaller>(environment, std::move(invitation), nonce, std::move(socket).value(),
        std::move(poller).value());
}

auto DoorCaller::now() const -> Time
{
    return Time(static_cast<std::int64_t>(environment.clock.now_microseconds()));
}

void DoorCaller::prepare()
{
    if (!environment.stunServers.empty())
        finder.emplace(environment, AddressFinder::resolve(environment), now());
}

auto DoorCaller::ownAddress() const -> std::optional<AddressFinder::Endpoint>
{
    return finder ? finder->found() : std::nullopt;
}

void DoorCaller::findAddress(GuestFlow& flow)
{
    if (!finder || flow.phase() != GuestFlow::Phase::Reaching)
        return;
    finder->ask(*socket, environment, now());
    if (finder->silent(now()))
        flow.end(GuestFlow::Ending::NoAddress);
}

auto DoorCaller::wait(std::chrono::milliseconds longest, const platform::StopToken& stop) -> bool
{
    const std::array requests{ platform::PollRequest{
        .pollable = socket.get(), .tag = 0, .interest = platform::PollEvent::readable } };
    const auto waited = poller->wait(requests, longest, stop);
    if (!waited)
        log::error("[SHARE] the guest could not wait for the host: {}", static_cast<int>(waited.error()));
    return waited.has_value();
}

auto DoorCaller::exchange(GuestFlow& flow, const Note& mine) -> std::optional<Note>
{
    static constexpr int mostPerTurn = 64;
    std::array<std::byte, Datagram::largest> buffer;
    for (int count = 0; count < mostPerTurn; ++count)
    {
        const auto received = socket->receive_from(buffer);
        if (!received)
            break;
        const std::span<const std::byte> datagram = std::span(buffer).first(received->size);
        if (finder && finder->hear(datagram, received->source))
            continue;
        if (received->source.address == invitation.host.address)
            handle(flow, datagram, received->source);
    }
    findAddress(flow);
    noteOwnPort();
    flow.tick(now());
    speak(flow, mine);
    return std::exchange(heard, std::nullopt);
}

void DoorCaller::noteOwnPort()
{
    const auto seen = ownAddress();
    if (!seen || ownPort == seen->port)
        return;
    log::info("[SHARE] this console is seen on port {}", seen->port);
    ownPort = seen->port;
}

void DoorCaller::speak(GuestFlow& flow, const Note& mine)
{
    const Time time = now();
    if (spoke && time - *spoke < repeatInterval)
        return;
    spoke = time;
    if (flow.phase() == GuestFlow::Phase::Reaching)
    {
        const std::vector<std::byte> hello = Datagram::encode(Hello{ nonce });
        transmit(hello);
        if (moved)
            static_cast<void>(socket->send_to(hello, *moved));
        return;
    }
    if (!cipher || !flow.exchanging())
        return;
    if (const auto sealed = cipher->seal(mine.encode().bytes()))
        transmit(*sealed);
}

void DoorCaller::handle(GuestFlow& flow, std::span<const std::byte> datagram, const AddressFinder::Endpoint& from)
{
    const std::optional<Datagram::Content> content = Datagram::parse(datagram);
    if (!content)
        return;
    if (const auto* challenge = std::get_if<Challenge>(&*content))
    {
        accept(flow, *challenge, from);
        return;
    }
    if (std::holds_alternative<Knock>(*content) && flow.phase() == GuestFlow::Phase::Reaching && from != invitation.host
        && from != moved)
    {
        log::info("[SHARE] the host knocked from port {}, not {}", from.port, invitation.host.port);
        moved = from;
        spoke.reset();
        return;
    }
    if (const auto* refused = std::get_if<Refused>(&*content))
    {
        if (refused->guest == nonce)
            flow.refused(refused->reason);
        return;
    }
    if (from != invitation.host)
        return;
    if (const auto* carried = std::get_if<Carried>(&*content))
    {
        side->deliver(DoorLine::hostAddress(), *carried);
        return;
    }
    const auto* sealed = std::get_if<Sealed>(&*content);
    if (!sealed || !cipher)
        return;
    if (const auto plain = cipher->open(*sealed))
        if (auto note = Note::decode(plain->bytes()))
            heard = std::move(note);
}

void DoorCaller::accept(GuestFlow& flow, const Challenge& challenge, const AddressFinder::Endpoint& from)
{
    if (challenge.guest != nonce || flow.phase() != GuestFlow::Phase::Reaching)
        return;
    const auto key = JoinKey::stretch(environment.crypto, invitation.code, challenge.host);
    if (key)
        cipher = SessionCipher::derive(environment.crypto, *key, challenge, SessionCipher::Side::Guest);
    if (!cipher)
    {
        flow.end(GuestFlow::Ending::Failed);
        return;
    }
    log::info("[SHARE] the host answered on port {}", from.port);
    invitation.host = from;
    side->connect(DoorLine::hostAddress(), [from, door = socket.get()](std::span<const std::byte> datagram) {
        return door->send_to(datagram, from).has_value();
    });
    static_cast<void>(flow.challenged(now()));
    spoke.reset();
}

void DoorCaller::transmit(std::span<const std::byte> datagram)
{
    static_cast<void>(socket->send_to(datagram, invitation.host));
}

}
