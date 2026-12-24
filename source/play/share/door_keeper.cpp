#include "play/share/door_keeper.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "log/log.hpp"

namespace akira::play::share {

namespace platform = libchiaking::platform;

auto DoorKeeper::open(Environment environment, Reception& reception, const std::vector<platform::IpAddress>& places,
    std::uint16_t port, std::shared_ptr<DoorLine> line) -> std::expected<std::unique_ptr<DoorKeeper>, Failure>
{
    auto code = JoinCode::generate(environment.random);
    Nonce nonce{};
    if (!code || !environment.random.fill_bytes(nonce))
        return std::unexpected(Failure::Random);
    auto key = JoinKey::stretch(environment.crypto, *code, nonce);
    if (!key)
        return std::unexpected(Failure::Key);
    auto poller = environment.network().pollers().create_poller();
    if (!poller)
        return std::unexpected(Failure::Socket);
    Sockets sockets;
    for (const platform::IpAddress& place : places)
    {
        auto socket = environment.network().sockets().create_udp_socket(place);
        if (!socket)
            return std::unexpected(Failure::Socket);
        if (const auto bound = (*socket)->bind({ .address = place, .port = port }); !bound)
        {
            log::error("[SHARE] port {} could not be opened: {}", port, static_cast<int>(bound.error()));
            return std::unexpected(Failure::Port);
        }
        if (line && !(*socket)->set_receive_buffer_size(DoorLine::receiveBuffer))
            log::warning("[SHARE] port {} kept its small receive buffer", port);
        sockets.push_back(std::move(socket).value());
    }
    auto keeper = std::make_unique<DoorKeeper>(Private{}, environment, reception, std::move(*code), nonce, std::move(*key),
        std::move(sockets), std::move(poller).value(), AddressFinder::resolve(environment), std::move(line));
    auto started = platform::Thread::start(environment.threading, "share-door", platform::ThreadRole::unspecified,
        [door = keeper.get()](const platform::StopToken& stop) { door->run(stop); });
    if (!started)
        return std::unexpected(Failure::Thread);
    keeper->thread = std::move(started).value();
    return keeper;
}

DoorKeeper::DoorKeeper(Private, Environment environment, Reception& reception, JoinCode code, const Nonce& nonce, JoinKey key,
    Sockets sockets, std::unique_ptr<platform::Poller> poller, std::vector<AddressFinder::Endpoint> addressServers,
    std::shared_ptr<DoorLine> line)
    : environment(std::move(environment))
    , reception(reception)
    , joinCode(std::move(code))
    , hostNonce(nonce)
    , key(std::move(key))
    , sockets(std::move(sockets))
    , poller(std::move(poller))
    , addressServers(std::move(addressServers))
    , line(std::move(line))
{
}

DoorKeeper::~DoorKeeper()
{
    thread = platform::Thread{};
    if (line)
        line->hangUp();
}

auto DoorKeeper::now() const -> Time
{
    return Time(static_cast<std::int64_t>(environment.clock.now_microseconds()));
}

void DoorKeeper::run(const platform::StopToken& stop)
{
    platform::Sleeper sleeper(environment.threading, environment.clock);
    std::vector<platform::PollRequest> requests;
    for (std::size_t index = 0; index < sockets.size(); ++index)
        requests.push_back({ .pollable = sockets[index].get(), .tag = index, .interest = platform::PollEvent::readable });
    while (!stop.stop_requested())
    {
        const auto waited = poller->wait(requests, pollWait, stop);
        if (!waited)
        {
            log::warning("[SHARE] the door could not wait for guests: {}", static_cast<int>(waited.error()));
            static_cast<void>(sleeper.sleep_for(errorWait, stop));
            continue;
        }
        for (const platform::PollReadiness& ready : waited->ready)
            receive(ready.tag);
        punch();
        std::erase_if(visitors, [this, time = now()](const Visitor& visitor) {
            const bool silent = time - visitor.heard >= silenceLimit;
            if (silent)
                part(visitor);
            return silent;
        });
    }
}

void DoorKeeper::findAddress()
{
    const std::lock_guard lock(punchMutex);
    if (!finder || finder->silent(now()))
        finder.emplace(environment, addressServers, now());
}

void DoorKeeper::call(const platform::SocketEndpoint& guest)
{
    const std::lock_guard lock(punchMutex);
    std::erase_if(called, [&guest](const Called& each) { return each.guest == guest; });
    if (called.size() >= mostCalled)
        called.erase(called.begin());
    called.push_back(Called{ .guest = guest, .began = now(), .knocked = std::nullopt });
    lastCall = Holepunch::Call::Calling;
    log::info("[SHARE] calling a guest on port {}", guest.port);
}

void DoorKeeper::hangUp()
{
    const std::lock_guard lock(punchMutex);
    called.clear();
    lastCall = Holepunch::Call::None;
}

auto DoorKeeper::holepunch() const -> std::optional<Holepunch>
{
    const std::lock_guard lock(punchMutex);
    if (!finder)
        return std::nullopt;
    Holepunch shown{ .seen = finder->found(), .portsDiffer = finder->portsDiffer(), .call = lastCall };
    if (shown.seen)
        shown.address = Holepunch::Address::Known;
    else if (finder->silent(now()))
        shown.address = Holepunch::Address::Unknown;
    return shown;
}

void DoorKeeper::punch()
{
    const std::lock_guard lock(punchMutex);
    if (!finder)
        return;
    const Time time = now();
    finder->ask(*sockets.front(), environment, time);
    if (const auto seen = finder->found(); seen && ownPort != seen->port)
    {
        log::info("[SHARE] this host is seen on port {}{}", seen->port, finder->portsDiffer() ? ", and on others" : "");
        ownPort = seen->port;
    }
    for (Called& each : called)
    {
        if (each.knocked && time - *each.knocked < knockInterval)
            continue;
        each.knocked = time;
        transmit(Datagram::encode(Knock{}), Place{ .socket = 0, .endpoint = each.guest });
    }
    if (std::erase_if(called, [time](const Called& each) { return time - each.began >= callLimit; }) > 0 && called.empty())
    {
        log::info("[SHARE] the holepunch got no answer");
        lastCall = Holepunch::Call::Unanswered;
    }
}

void DoorKeeper::reached(const platform::SocketEndpoint& guest)
{
    const std::lock_guard lock(punchMutex);
    if (std::erase_if(called, [&guest](const Called& each) { return each.guest.address == guest.address; }) > 0 && called.empty())
        lastCall = Holepunch::Call::None;
}

void DoorKeeper::receive(std::size_t socket)
{
    static constexpr int mostPerWait = 64;
    std::array<std::byte, Datagram::largest> buffer;
    for (int count = 0; count < mostPerWait; ++count)
    {
        const auto received = sockets[socket]->receive_from(buffer);
        if (!received)
            return;
        const std::span<const std::byte> datagram = std::span(buffer).first(received->size);
        {
            const std::lock_guard lock(punchMutex);
            if (finder && finder->hear(datagram, received->source))
                continue;
        }
        handle(datagram, Place{ .socket = socket, .endpoint = received->source });
    }
}

void DoorKeeper::handle(std::span<const std::byte> datagram, const Place& from)
{
    const std::optional<Datagram::Content> content = Datagram::parse(datagram);
    if (!content)
        return;
    if (const auto* hello = std::get_if<Hello>(&*content))
        answer(*hello, from);
    else if (const auto* sealed = std::get_if<Sealed>(&*content))
        unseal(*sealed, from);
    else if (const auto* carried = std::get_if<Carried>(&*content))
        carry(*carried, from);
}

void DoorKeeper::carry(const Carried& carried, const Place& from)
{
    const auto known = std::ranges::find(visitors, from, &Visitor::place);
    if (known == visitors.end() || !line)
        return;
    known->heard = now();
    line->deliver(known->lined, carried);
}

void DoorKeeper::part(const Visitor& visitor)
{
    if (line)
        line->disconnect(visitor.lined);
}

void DoorKeeper::answer(const Hello& hello, const Place& from)
{
    if (std::ranges::contains(spent, hello.guest))
        return;
    std::erase_if(callers, [&from](const Caller& caller) { return caller.place == from; });
    if (callers.size() >= mostCallers)
        callers.erase(callers.begin());
    const Challenge challenge{ .guest = hello.guest, .host = hostNonce };
    callers.push_back(Caller{ .place = from, .challenge = challenge });
    transmit(Datagram::encode(challenge), from);
}

void DoorKeeper::unseal(const Sealed& sealed, const Place& from)
{
    if (const auto known = std::ranges::find(visitors, from, &Visitor::place); known != visitors.end())
    {
        if (const auto plain = known->cipher.open(sealed))
        {
            act(*known, *plain);
            return;
        }
    }
    welcome(sealed, from);
}

void DoorKeeper::welcome(const Sealed& sealed, const Place& from)
{
    const auto caller = std::ranges::find(callers, from, &Caller::place);
    if (caller == callers.end())
        return;
    const Nonce nonce = caller->challenge.guest;
    auto cipher = SessionCipher::derive(environment.crypto, key, caller->challenge, SessionCipher::Side::Host);
    if (!cipher)
        return;
    const auto plain = cipher->open(sealed);
    if (!plain)
    {
        log::warning("[SHARE] a guest knocked with the wrong code");
        callers.erase(caller);
        refuse(nonce, Refusal::WrongCode, from);
        return;
    }
    const auto admitted = reception.admit();
    if (!admitted)
    {
        if (admitted.error() == Reception::Turned::NotReady)
            return;
        callers.erase(caller);
        refuse(nonce, Refusal::Full, from);
        return;
    }
    callers.erase(caller);
    if (spent.size() >= mostNonces)
        spent.erase(spent.begin());
    spent.push_back(nonce);
    std::erase_if(visitors, [this, &from](const Visitor& visitor) {
        if (visitor.place != from)
            return false;
        part(visitor);
        return true;
    });
    visitors.push_back(Visitor{ .place = from,
        .cipher = std::move(*cipher),
        .guest = *admitted,
        .lined = DoorLine::guestAddress(nonce),
        .heard = now() });
    if (line)
        line->connect(visitors.back().lined, [socket = sockets[from.socket].get(), to = from.endpoint](std::span<const std::byte> datagram) {
            return socket->send_to(datagram, to).has_value();
        });
    reached(from.endpoint);
    log::info("[SHARE] guest {} knocked with the right code", static_cast<std::uint32_t>(*admitted));
    act(visitors.back(), *plain);
}

void DoorKeeper::act(Visitor& visitor, const libchiaking::SecretBytes& plain)
{
    visitor.heard = now();
    if (const std::optional<Note> note = Note::decode(plain.bytes()))
        reception.received(visitor.guest, *note);
    const Note reply = reception.noteFor(visitor.guest).value_or(Note::farewell());
    if (const auto sealed = visitor.cipher.seal(reply.encode().bytes()))
        transmit(*sealed, visitor.place);
}

void DoorKeeper::refuse(const Nonce& guest, Refusal reason, const Place& to)
{
    transmit(Datagram::encode(Refused{ .guest = guest, .reason = reason }), to);
}

void DoorKeeper::transmit(std::span<const std::byte> datagram, const Place& to)
{
    static_cast<void>(sockets[to.socket]->send_to(datagram, to.endpoint));
}

}
