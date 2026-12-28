#include "test_util.hpp"

#include <atomic>
#include <chrono>
#include <functional>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include <libchiaking/platform/crypto/openssl/provider.hpp>
#include <libchiaking/platform/net/default.hpp>

#include "play/share/address_finder.hpp"
#include "play/share/door_caller.hpp"
#include "network/public_address.hpp"
#include "network/router_ports.hpp"
#include "play/share/door_keeper.hpp"
#include "play/share/host_address.hpp"
#include "play/share/guest_flow.hpp"
#include "play/share/join_code.hpp"
#include "play/share/lined_network.hpp"
#include "play/share/note.hpp"
#include "play/share/session_cipher.hpp"
#include "util/byte_codec.hpp"

using namespace akira::play::share;
using namespace std::chrono_literals;
using Phase = GuestFlow::Phase;
using Ending = GuestFlow::Ending;
using Progress = GuestFlow::Progress;

namespace {

class ShareWorld {
public:
    auto environment() -> Environment
    {
        return Environment{ .lan = network, .threading = threading, .clock = clock, .random = random, .crypto = crypto };
    }

    auto now() const -> GuestFlow::Time { return GuestFlow::Time(static_cast<std::int64_t>(clock.now_microseconds())); }

    auto cipher(const char* code, SessionCipher::Side side) -> SessionCipher
    {
        const Challenge nonces{ .guest = { std::byte{ 1 } }, .host = { std::byte{ 2 } } };
        return *SessionCipher::derive(crypto, *JoinKey::stretch(crypto, *JoinCode::parse(code), nonces.host), nonces, side);
    }

    static auto eventually(const std::function<bool()>& reached) -> bool
    {
        for (int attempt = 0; attempt < 400 && !reached(); ++attempt)
            std::this_thread::sleep_for(5ms);
        return reached();
    }

    libchiaking::platform::DefaultThreadingProvider threading;
    libchiaking::platform::SteadyClock clock;
    libchiaking::platform::SystemSecureRandom random;
    libchiaking::platform::openssl::OpenSslCryptoProvider crypto;
    libchiaking::platform::DefaultNetworkProvider network{ threading, clock };
};

class RecordingReception final : public Reception {
public:
    auto admit() -> std::expected<GuestId, Turned> override
    {
        const std::lock_guard lock(mutex);
        if (notReady > 0)
        {
            --notReady;
            return std::unexpected(Turned::NotReady);
        }
        if (said.size() >= capacity)
            return std::unexpected(Turned::Full);
        const GuestId id{ static_cast<std::uint32_t>(said.size() + 1) };
        said.emplace(id, std::string());
        return id;
    }
    void received(GuestId guest, const Note& note) override
    {
        const std::lock_guard lock(mutex);
        said[guest] = std::string(note.text()) + "/" + std::string(note.code());
    }
    auto noteFor(GuestId guest) const -> std::optional<Note> override
    {
        const std::lock_guard lock(mutex);
        Note note;
        static_cast<void>(note.write("RCP1:invitation " + std::to_string(static_cast<std::uint32_t>(guest))));
        static_cast<void>(note.writeCode("4321"));
        return note;
    }
    auto heardFrom(GuestId guest) const -> std::string
    {
        const std::lock_guard lock(mutex);
        const auto found = said.find(guest);
        return found == said.end() ? std::string() : found->second;
    }
    auto admitted() const -> std::size_t
    {
        const std::lock_guard lock(mutex);
        return said.size();
    }

    mutable std::mutex mutex;
    std::map<GuestId, std::string> said;
    std::size_t capacity = 3;
    int notReady = 0;
};

class Visitor {
public:
    Visitor(ShareWorld& world, std::uint16_t port, JoinCode code)
        : world(world)
        , flow(world.now())
        , door(DoorCaller::open(world.environment(),
              Invitation{ .host = { libchiaking::platform::IpAddress::loopback_ipv4(), port }, .code = std::move(code) }))
    {
        static_cast<void>(mine.write("RCP1:reply"));
        static_cast<void>(mine.writeCode("1234"));
    }

    auto until(const std::function<bool()>& reached) -> bool
    {
        for (int attempt = 0; attempt < 400 && !reached(); ++attempt)
        {
            if (auto note = door->exchange(flow, mine))
                heard = std::move(note);
            static_cast<void>(door->wait(10ms, {}));
        }
        return reached();
    }

    ShareWorld& world;
    GuestFlow flow;
    Note mine;
    std::optional<Note> heard;
    std::unique_ptr<DoorCaller> door;
};

auto openDoor(ShareWorld& world, Reception& reception, std::uint16_t port) -> std::unique_ptr<DoorKeeper>
{
    auto opened = DoorKeeper::open(world.environment(), reception, { libchiaking::platform::IpAddress::any_ipv4() }, port);
    return opened ? std::move(*opened) : nullptr;
}

}

TEST(share_code_is_typed_forgivingly_and_shown_in_groups)
{
    ShareWorld world;
    const auto code = JoinCode::generate(world.random);
    REQUIRE(code.has_value());
    CHECK(code->shown().size() == 9);
    CHECK(JoinCode::parse(code->shown())->shown() == code->shown());
    CHECK(JoinCode::parse(" abcd efgh ")->shown() == "ABCD-EFGH");
    CHECK(!JoinCode::parse("ABCDEFG").has_value());
    CHECK(!JoinCode::parse("ABCDEFG0").has_value());
}

TEST(share_note_survives_the_trip_and_refuses_nonsense)
{
    Note note;
    CHECK(note.write("RCP1:text"));
    CHECK(note.writeCode("0042"));
    CHECK(!note.writeCode("42"));
    CHECK(!note.write(std::string(Note::longestText + 1, 'x')));
    const auto read = Note::decode(note.encode().bytes());
    REQUIRE(read.has_value());
    CHECK(read->text() == "RCP1:text");
    CHECK(read->code() == "0042");
    CHECK(!Note::decode({}).has_value());
    const std::array wrongDigits{ std::byte{ 3 }, std::byte{ '1' }, std::byte{ '2' }, std::byte{ '3' } };
    CHECK(!Note::decode(wrongDigits).has_value());
    const std::array cutShort{ std::byte{ 4 }, std::byte{ '1' } };
    CHECK(!Note::decode(cutShort).has_value());
}

TEST(share_cipher_refuses_a_wrong_code_a_replay_and_an_altered_message)
{
    ShareWorld world;
    SessionCipher host = world.cipher("ABCDEFGH", SessionCipher::Side::Host);
    SessionCipher guest = world.cipher("ABCDEFGH", SessionCipher::Side::Guest);
    SessionCipher stranger = world.cipher("ABCDEFGJ", SessionCipher::Side::Guest);
    const std::array plain{ std::byte{ 1 }, std::byte{ 2 }, std::byte{ 3 } };
    auto made = *guest.seal(plain);
    const auto sealed = [](std::span<const std::byte> bytes) { return std::get<Sealed>(*Datagram::parse(bytes)); };
    const auto opened = host.open(sealed(made));
    REQUIRE(opened.has_value());
    CHECK(std::ranges::equal(opened->bytes(), plain));
    CHECK(!host.open(sealed(made)).has_value());
    CHECK(!host.open(sealed(*stranger.seal(plain))).has_value());
    auto altered = *guest.seal(plain);
    altered[altered.size() / 2] ^= std::byte{ 1 };
    CHECK(!host.open(sealed(altered)).has_value());
}

TEST(share_guest_flow_walks_from_the_door_to_playing)
{
    GuestFlow flow(0s);
    CHECK(!flow.invited(0s));
    CHECK(flow.challenged(1s));
    CHECK(flow.exchanging());
    CHECK(flow.invited(2s));
    CHECK(flow.exchanging());
    flow.progressed(Progress::verifying);
    CHECK(flow.phase() == Phase::Connecting);
    flow.progressed(Progress::waiting_for_seat);
    CHECK(flow.phase() == Phase::Waiting);
    CHECK(!flow.exchanging());
    flow.refused(Refusal::Full);
    flow.tick(10min);
    CHECK(flow.phase() == Phase::Waiting);
    flow.progressed(Progress::playing);
    CHECK(flow.phase() == Phase::Playing);
    flow.end(Ending::HostStopped);
    flow.end(Ending::Failed);
    CHECK(flow.ending() == Ending::HostStopped);
}

TEST(share_guest_flow_gives_up_on_a_silent_host)
{
    GuestFlow unreached(0s);
    unreached.tick(GuestFlow::reachLimit - 1ms);
    CHECK(unreached.phase() == Phase::Reaching);
    unreached.tick(GuestFlow::reachLimit);
    CHECK(unreached.ending() == Ending::Unreachable);
    GuestFlow knocked(0s);
    CHECK(knocked.challenged(5s));
    knocked.tick(5s + GuestFlow::knockLimit);
    CHECK(knocked.ending() == Ending::HostLost);
    GuestFlow stranded(0s);
    CHECK(stranded.challenged(1s));
    CHECK(stranded.invited(3s));
    stranded.tick(3s + GuestFlow::connectLimit - 1ms);
    CHECK(stranded.phase() == Phase::Connecting);
    stranded.tick(3s + GuestFlow::connectLimit);
    CHECK(stranded.ending() == Ending::NoPath);
}

TEST(share_door_swaps_both_notes_with_the_right_code)
{
    ShareWorld world;
    RecordingReception reception;
    reception.notReady = 2;
    const auto door = openDoor(world, reception, 39311);
    REQUIRE(door != nullptr);
    Visitor visitor(world, 39311, *JoinCode::parse(door->code()));
    REQUIRE(visitor.until([&visitor] { return visitor.heard.has_value(); }));
    CHECK(visitor.heard->text() == "RCP1:invitation 1");
    CHECK(visitor.heard->code() == "4321");
    CHECK(reception.heardFrom(GuestId{ 1 }) == "RCP1:reply/1234");
    CHECK(reception.admitted() == 1);
}

TEST(share_door_turns_away_a_wrong_code)
{
    ShareWorld world;
    RecordingReception reception;
    const auto door = openDoor(world, reception, 39312);
    REQUIRE(door != nullptr);
    Visitor visitor(world, 39312, *JoinCode::parse("ABCDEFGH"));
    REQUIRE(visitor.until([&visitor] { return visitor.flow.phase() == Phase::Ended; }));
    CHECK(visitor.flow.ending() == Ending::WrongCode);
    CHECK(reception.admitted() == 0);
}

TEST(share_door_serves_three_guests_and_turns_away_a_fourth)
{
    ShareWorld world;
    RecordingReception reception;
    const auto door = openDoor(world, reception, 39313);
    REQUIRE(door != nullptr);
    std::vector<std::unique_ptr<Visitor>> visitors;
    for (int count = 0; count < 3; ++count)
    {
        visitors.push_back(std::make_unique<Visitor>(world, 39313, *JoinCode::parse(door->code())));
        Visitor& visitor = *visitors.back();
        REQUIRE(visitor.until([&visitor] { return visitor.heard.has_value(); }));
        CHECK(visitor.heard->text() == "RCP1:invitation " + std::to_string(count + 1));
    }
    Visitor late(world, 39313, *JoinCode::parse(door->code()));
    REQUIRE(late.until([&late] { return late.flow.phase() == Phase::Ended; }));
    CHECK(late.flow.ending() == Ending::Full);
}

namespace {

class ScriptedRouter final : public libchiaking::platform::GatewayProvider {
public:
    using Endpoint = libchiaking::platform::SocketEndpoint;
    using Error = libchiaking::platform::GatewayError;

    explicit ScriptedRouter(libchiaking::Expected<libchiaking::platform::IpAddress, Error> answer)
        : answer(std::move(answer))
    {
    }

    auto discover(const libchiaking::platform::StopToken& stop, std::chrono::milliseconds)
        -> libchiaking::Expected<std::unique_ptr<libchiaking::platform::GatewaySession>, Error> override
    {
        while (stalled && !stop.stop_requested())
            std::this_thread::sleep_for(1ms);
        if (stop.stop_requested())
            return libchiaking::unexpected(Error::cancelled);
        return std::unique_ptr<libchiaking::platform::GatewaySession>(std::make_unique<Session>(*this));
    }

    libchiaking::Expected<libchiaking::platform::IpAddress, Error> answer;
    std::atomic<bool> stalled{ false };
    std::atomic<int> open{ 0 };
    std::vector<std::uint16_t> asked;
    std::set<std::uint16_t> taken;

private:
    class Session final : public libchiaking::platform::GatewaySession {
    public:
        explicit Session(ScriptedRouter& router)
            : router(router)
        {
            ++router.open;
        }
        ~Session() override { --router.open; }
        auto local_address() const -> libchiaking::platform::IpAddress override
        {
            return libchiaking::platform::IpAddress::ipv4({ 192, 168, 1, 20 });
        }
        auto map_udp(std::uint16_t port, const libchiaking::platform::StopToken&)
            -> libchiaking::Expected<Endpoint, Error> override
        {
            return map_udp_from(port, port, {});
        }
        auto map_udp_from(std::uint16_t, std::uint16_t seen, const libchiaking::platform::StopToken&)
            -> libchiaking::Expected<Endpoint, Error> override
        {
            router.asked.push_back(seen);
            if (!router.answer || router.taken.contains(seen))
                return libchiaking::unexpected(router.answer ? Error::network : router.answer.error());
            return Endpoint{ .address = *router.answer, .port = seen };
        }
        auto close() -> libchiaking::Expected<void, Error> override { return {}; }

    private:
        ScriptedRouter& router;
    };
};

auto settledState(ShareWorld& world, ScriptedRouter* router) -> akira::network::RouterPorts::State
{
    akira::network::RouterPorts port(router, world.threading, 9298, 3);
    for (int attempt = 0; attempt < 1000 && std::holds_alternative<akira::network::RouterPorts::Asking>(port.state()); ++attempt)
        std::this_thread::sleep_for(1ms);
    return port.state();
}

}

TEST(router_ports_open_one_for_the_door_and_one_for_each_guest)
{
    ShareWorld world;
    ScriptedRouter router(libchiaking::platform::IpAddress::ipv4({ 203, 0, 113, 7 }));
    const auto state = settledState(world, &router);
    const auto* open = std::get_if<akira::network::RouterPorts::Opened>(&state);
    REQUIRE(open != nullptr);
    CHECK(HostAddress::shown(open->door) == "203.0.113.7");
    const std::vector<std::uint16_t> wanted{ 9298, 9299, 9300, 9301 };
    CHECK(router.asked == wanted);
    REQUIRE(open->guests.size() == 3);
    CHECK(open->guests.back().local == 9301);
    CHECK(open->guests.back().seen.port == 9301);
    CHECK(router.open == 0);
}

TEST(router_ports_step_around_another_console_at_home)
{
    ShareWorld world;
    ScriptedRouter router(libchiaking::platform::IpAddress::ipv4({ 203, 0, 113, 7 }));
    router.taken = { 9298, 9299, 9300, 9301, 9308 };
    const auto state = settledState(world, &router);
    const auto* open = std::get_if<akira::network::RouterPorts::Opened>(&state);
    REQUIRE(open != nullptr);
    CHECK(HostAddress::shown(open->door) == "203.0.113.7:9318");
    REQUIRE(open->guests.size() == 3);
    CHECK(open->guests.front().local == 9299);
    CHECK(open->guests.front().seen.port == 9309);
}

TEST(router_ports_tell_a_shared_address_from_a_refusal)
{
    using Refusal = akira::network::RouterPorts::Refusal;
    ShareWorld world;
    ScriptedRouter shared(libchiaking::platform::IpAddress::ipv4({ 100, 72, 1, 9 }));
    CHECK(settledState(world, &shared) == akira::network::RouterPorts::State(Refusal::SharedAddress));
    ScriptedRouter refusing(libchiaking::unexpected(ScriptedRouter::Error::network));
    CHECK(settledState(world, &refusing) == akira::network::RouterPorts::State(Refusal::Declined));
    CHECK(settledState(world, nullptr) == akira::network::RouterPorts::State(Refusal::NoRouter));
}

TEST(router_ports_stop_asking_when_sharing_stops)
{
    ShareWorld world;
    ScriptedRouter router(libchiaking::unexpected(ScriptedRouter::Error::network));
    router.stalled = true;
    const auto began = std::chrono::steady_clock::now();
    {
        const akira::network::RouterPorts port(&router, world.threading, 9298, 3);
        CHECK(std::holds_alternative<akira::network::RouterPorts::Asking>(port.state()));
    }
    CHECK(std::chrono::steady_clock::now() - began < 1s);
}

TEST(public_address_knows_which_addresses_the_internet_can_reach)
{
    const auto reachable = [](const char* text) {
        return akira::network::PublicAddress::reachable(*libchiaking::platform::parse_ip_address(text));
    };
    for (const char* text : { "8.8.8.8", "100.63.255.255", "100.128.0.1", "172.15.0.1", "172.32.0.1", "192.167.1.1", "203.0.113.7" })
        CHECK(reachable(text));
    for (const char* text : { "10.1.2.3", "100.64.0.1", "172.16.0.1", "172.31.255.255", "192.168.0.1", "169.254.1.1", "127.0.0.1", "0.0.0.0", "224.0.0.1" })
        CHECK(!reachable(text));
}

TEST(share_door_refuses_a_port_already_taken)
{
    ShareWorld world;
    RecordingReception reception;
    auto opened = DoorKeeper::open(world.environment(), reception,
        { libchiaking::platform::IpAddress::ipv4({ 127, 0, 0, 1 }), libchiaking::platform::IpAddress::loopback_ipv4() }, 39314);
    CHECK(!opened.has_value());
}

namespace {

namespace net = libchiaking::platform;

class SkippingClock final : public net::ClockProvider {
public:
    auto now_microseconds() const noexcept -> std::uint64_t override { return steady.now_microseconds() + skipped.load(); }
    void skip(std::chrono::microseconds time) { skipped += static_cast<std::uint64_t>(time.count()); }

private:
    net::SteadyClock steady;
    std::atomic<std::uint64_t> skipped{ 0 };
};

class Internet {
public:
    static auto shown(net::SocketEndpoint wire) -> net::SocketEndpoint
    {
        if (wire.address.is_loopback())
            wire.address = home;
        return wire;
    }

    static auto wire(net::SocketEndpoint shown) -> net::SocketEndpoint
    {
        if (shown.address == home)
            shown.address = net::IpAddress::loopback_ipv4();
        return shown;
    }

private:
    static constexpr net::IpAddress home = net::IpAddress::ipv4({ 203, 0, 113, 7 });
};

class HomeRouter final : public net::NetworkProvider, private net::SocketProvider, private net::PollerProvider {
public:
    template <class Value>
    using Result = libchiaking::Expected<Value, net::NetError>;

    explicit HomeRouter(net::NetworkProvider& outside)
        : outside(outside)
    {
    }

    auto sockets() noexcept -> net::SocketProvider& override { return *this; }
    auto pollers() noexcept -> net::PollerProvider& override { return *this; }
    auto dns() noexcept -> net::DnsProvider& override { return outside.dns(); }
    auto interfaces() noexcept -> net::InterfacesProvider& override { return outside.interfaces(); }
    auto capabilities() const noexcept -> net::NetworkCapabilities override { return outside.capabilities(); }

    std::atomic<int> dropped{ 0 };
    std::set<std::uint16_t> forwarded;
    std::optional<net::IpAddress> bound;
    std::size_t largestBuffer = std::numeric_limits<std::size_t>::max();
    std::size_t buffer = 0;

private:
    class Socket final : public net::UdpSocket {
    public:
        Socket(HomeRouter& router, std::unique_ptr<net::UdpSocket> real)
            : router(router)
            , real(std::move(real))
        {
        }

        auto owner() const noexcept -> const net::NetworkProvider& override { return router; }
        auto bind(const net::SocketEndpoint& endpoint) -> Result<void> override
        {
            router.bound = endpoint.address;
            forwarded = router.forwarded.contains(endpoint.port);
            return real->bind(endpoint);
        }
        auto send_to(std::span<const std::byte> datagram, const net::SocketEndpoint& to) -> Result<std::size_t> override
        {
            if (!std::ranges::contains(opened, to))
                opened.push_back(to);
            return real->send_to(datagram, Internet::wire(to));
        }
        auto receive_from(std::span<std::byte> buffer) -> Result<net::UdpReceiveResult> override
        {
            while (true)
            {
                auto received = real->receive_from(buffer);
                if (received && std::ranges::contains(opened, Internet::shown(received->source)))
                    received->source = Internet::shown(received->source);
                if (!received || forwarded || std::ranges::contains(opened, received->source))
                    return received;
                ++router.dropped;
            }
        }
        auto set_boolean_option(net::SocketOption option, bool enabled) -> Result<void> override
        {
            return real->set_boolean_option(option, enabled);
        }
        auto set_receive_buffer_size(std::size_t bytes) -> Result<void> override
        {
            if (bytes > router.largestBuffer)
                return libchiaking::unexpected(net::NetError::invalid_argument);
            router.buffer = bytes;
            return real->set_receive_buffer_size(bytes);
        }
        auto receive_buffer_size() -> Result<std::size_t> override { return router.buffer; }
        auto local_endpoint() -> Result<net::SocketEndpoint> override { return real->local_endpoint(); }
        auto close() -> Result<void> override { return real->close(); }

        HomeRouter& router;
        std::unique_ptr<net::UdpSocket> real;
        std::vector<net::SocketEndpoint> opened;
        bool forwarded = false;
    };

    class Poller final : public net::Poller {
    public:
        Poller(HomeRouter& router, std::unique_ptr<net::Poller> real)
            : router(router)
            , real(std::move(real))
        {
        }

        auto owner() const noexcept -> const net::NetworkProvider& override { return router; }
        auto wake() -> Result<void> override { return real->wake(); }
        auto wait(std::span<const net::PollRequest> requests, std::chrono::nanoseconds timeout, const net::StopToken& stop)
            -> Result<net::PollWaitResult> override
        {
            std::vector<net::PollRequest> inner(requests.begin(), requests.end());
            for (net::PollRequest& request : inner)
                request.pollable = dynamic_cast<const Socket&>(*request.pollable).real.get();
            return real->wait(inner, timeout, stop);
        }

    private:
        HomeRouter& router;
        std::unique_ptr<net::Poller> real;
    };

    auto create_udp_socket(const net::IpAddress& family) -> Result<std::unique_ptr<net::UdpSocket>> override
    {
        auto made = outside.sockets().create_udp_socket(family);
        if (!made)
            return libchiaking::unexpected(made.error());
        return std::unique_ptr<net::UdpSocket>(std::make_unique<Socket>(*this, std::move(made).value()));
    }
    auto create_tcp_socket(const net::IpAddress&) -> Result<std::unique_ptr<net::TcpSocket>> override
    {
        return libchiaking::unexpected(net::NetError::not_supported);
    }
    auto create_tcp_listener(const net::IpAddress&) -> Result<std::unique_ptr<net::TcpListener>> override
    {
        return libchiaking::unexpected(net::NetError::not_supported);
    }
    auto create_poller() -> Result<std::unique_ptr<net::Poller>> override
    {
        auto made = outside.pollers().create_poller();
        if (!made)
            return libchiaking::unexpected(made.error());
        return std::unique_ptr<net::Poller>(std::make_unique<Poller>(*this, std::move(made).value()));
    }

    net::NetworkProvider& outside;
};

class AddressServer {
public:
    AddressServer(ShareWorld& world, std::uint16_t port, std::uint16_t portShift = 0)
        : socket(std::move(world.network.sockets().create_udp_socket(net::IpAddress::loopback_ipv4())).value())
        , portShift(portShift)
    {
        REQUIRE(socket->bind({ net::IpAddress::loopback_ipv4(), port }).has_value());
        thread = std::jthread([this](const std::stop_token& stop) {
            while (!stop.stop_requested())
            {
                if (!answerOne())
                    std::this_thread::sleep_for(1ms);
            }
        });
    }

    static auto reply(std::span<const std::byte> asked, const net::SocketEndpoint& seen) -> std::vector<std::byte>
    {
        akira::util::ByteWriter made;
        made.number(std::uint16_t{ 0x0101 });
        made.number(std::uint16_t{ 12 });
        made.bytes(asked.subspan(4, 16));
        made.number(std::uint16_t{ 0x0020 });
        made.number(std::uint16_t{ 8 });
        made.number(std::uint16_t{ 1 });
        made.number(static_cast<std::uint16_t>(seen.port ^ 0x2112));
        made.number(seen.address.ipv4_number() ^ 0x2112A442U);
        return made.take();
    }

private:
    auto answerOne() -> bool
    {
        std::array<std::byte, 512> buffer;
        const auto received = socket->receive_from(buffer);
        if (!received || received->size < 20)
            return false;
        net::SocketEndpoint seen = Internet::shown(received->source);
        seen.port = static_cast<std::uint16_t>(seen.port + portShift);
        static_cast<void>(socket->send_to(reply(std::span(buffer).first(received->size), seen), received->source));
        return true;
    }

    std::unique_ptr<net::UdpSocket> socket;
    std::uint16_t portShift;
    std::jthread thread;
};

class PunchWorld {
public:
    auto side(HomeRouter& router) -> Environment
    {
        Environment made{ .lan = router, .threading = world.threading, .clock = clock, .random = world.random, .crypto = world.crypto };
        made.stunServers = servers;
        return made;
    }

    ShareWorld world;
    SkippingClock clock;
    HomeRouter hostRouter{ world.network };
    HomeRouter guestRouter{ world.network };
    std::vector<std::string> servers;
};

}

TEST(share_address_is_read_with_either_port_mark_and_shown_with_its_port)
{
    const net::SocketEndpoint address{ net::IpAddress::ipv4({ 203, 0, 113, 7 }), 40123 };
    CHECK(HostAddress::withPort(address) == "203.0.113.7:40123");
    for (const char* typed : { "203.0.113.7:40123", "203.0.113.7-40123", " 203.0.113.7:40123 " })
        CHECK(HostAddress::parseWithPort(typed) == address);
    for (const char* typed : { "203.0.113.7", "203.0.113.7:", "203.0.113.7:0", "203.0.113.7:65536", "203.0.113.7:1-2", "203.0.113:40123", "" })
        CHECK(!HostAddress::parseWithPort(typed).has_value());
    CHECK(HostAddress::parse("203.0.113.7")->port == Datagram::port);
    CHECK(HostAddress::withPort({ address.address, Datagram::port }) == "203.0.113.7:9298");
}

TEST(share_guest_speaks_from_the_tunnel_only_when_the_host_is_behind_it)
{
    ShareWorld world;
    HomeRouter router{ world.network };
    Environment made = world.environment();
    Environment guest{ .lan = router, .threading = made.threading, .clock = made.clock, .random = made.random, .crypto = made.crypto };
    const auto invitation = [] {
        return Invitation{ .host = { net::IpAddress::loopback_ipv4(), 39471 }, .code = *JoinCode::parse("66Z6-4R7M") };
    };
    REQUIRE(DoorCaller::open(guest, invitation()) != nullptr);
    CHECK(router.bound == net::IpAddress::any_ipv4());
    guest.tunnel = net::IpAddress::loopback_ipv4();
    REQUIRE(DoorCaller::open(guest, invitation()) != nullptr);
    CHECK(router.bound == net::IpAddress::loopback_ipv4());
}

TEST(share_door_settles_for_the_largest_receive_buffer_it_is_allowed)
{
    ShareWorld world;
    HomeRouter router{ world.network };
    const auto socket = static_cast<net::NetworkProvider&>(router).sockets().create_udp_socket(net::IpAddress::loopback_ipv4());
    REQUIRE(socket.has_value());
    router.largestBuffer = 300 * 1024;
    CHECK(DoorLine::widen(**socket));
    CHECK(router.buffer == 256 * 1024);
    router.largestBuffer = 0;
    CHECK(DoorLine::widen(**socket));
    CHECK(router.buffer == 256 * 1024);
    router.buffer = 0;
    CHECK(!DoorLine::widen(**socket));
}

TEST(share_holepunch_gets_through_two_home_routers_once_both_sides_send)
{
    PunchWorld punch;
    const AddressServer server(punch.world, 39401);
    punch.servers = { "127.0.0.1:39401" };
    RecordingReception reception;
    auto door = DoorKeeper::open(punch.side(punch.hostRouter), reception, { net::IpAddress::any_ipv4() }, 39315);
    REQUIRE(door.has_value());
    CHECK(!(*door)->holepunch().has_value());
    (*door)->findAddress();
    REQUIRE(ShareWorld::eventually([&door] { return (*door)->holepunch()->address == Holepunch::Address::Known; }));
    REQUIRE((*door)->holepunch()->seen.has_value());
    const auto typed = HostAddress::parseWithPort(HostAddress::withPort(*(*door)->holepunch()->seen));
    REQUIRE(typed.has_value());
    CHECK(typed->port == 39315);
    Invitation invitation{ .host = *typed, .code = *JoinCode::parse((*door)->code()) };

    GuestFlow flow(std::chrono::microseconds(punch.clock.now_microseconds()), true);
    const auto caller = DoorCaller::open(punch.side(punch.guestRouter), std::move(invitation));
    REQUIRE(caller != nullptr);
    caller->prepare();
    std::optional<Note> heard;
    const auto turn = [&](int turns, const std::function<bool()>& reached) {
        for (; turns > 0 && !reached(); --turns)
        {
            if (auto note = caller->exchange(flow, Note()))
                heard = std::move(note);
            static_cast<void>(caller->wait(5ms, {}));
        }
        return reached();
    };
    REQUIRE(turn(400, [&caller] { return caller->ownAddress().has_value(); }));
    CHECK(!turn(150, [&flow] { return flow.phase() != Phase::Reaching; }));
    CHECK(punch.hostRouter.dropped > 0);
    CHECK(reception.admitted() == 0);

    (*door)->call(*caller->ownAddress());
    CHECK((*door)->holepunch()->call == Holepunch::Call::Calling);
    REQUIRE(turn(600, [&heard] { return heard.has_value(); }));
    CHECK(heard->text() == "RCP1:invitation 1");
    CHECK((*door)->holepunch()->call == Holepunch::Call::None);
}

TEST(share_holepunch_admits_when_nobody_answers)
{
    PunchWorld punch;
    const AddressServer server(punch.world, 39402);
    punch.servers = { "127.0.0.1:39402" };
    RecordingReception reception;
    auto door = DoorKeeper::open(punch.side(punch.hostRouter), reception, { net::IpAddress::any_ipv4() }, 39316);
    REQUIRE(door.has_value());
    (*door)->findAddress();
    (*door)->call({ net::IpAddress::loopback_ipv4(), 39399 });
    std::this_thread::sleep_for(100ms);
    CHECK((*door)->holepunch()->call == Holepunch::Call::Calling);
    punch.clock.skip(1min);
    CHECK(ShareWorld::eventually([&door] { return (*door)->holepunch()->call == Holepunch::Call::Unanswered; }));
}

TEST(share_holepunch_stops_calling_when_the_host_cancels)
{
    PunchWorld punch;
    const AddressServer server(punch.world, 39408);
    punch.servers = { "127.0.0.1:39408" };
    RecordingReception reception;
    auto door = DoorKeeper::open(punch.side(punch.hostRouter), reception, { net::IpAddress::any_ipv4() }, 39320);
    REQUIRE(door.has_value());
    (*door)->findAddress();
    (*door)->call({ net::IpAddress::loopback_ipv4(), 39399 });
    CHECK((*door)->holepunch()->call == Holepunch::Call::Calling);
    (*door)->hangUp();
    CHECK((*door)->holepunch()->call == Holepunch::Call::None);
    punch.clock.skip(1min);
    std::this_thread::sleep_for(100ms);
    CHECK((*door)->holepunch()->call == Holepunch::Call::None);
}

TEST(share_holepunch_warns_about_a_router_that_changes_ports)
{
    PunchWorld punch;
    const AddressServer first(punch.world, 39403);
    const AddressServer second(punch.world, 39404, 7);
    punch.servers = { "127.0.0.1:39403", "127.0.0.1:39404" };
    RecordingReception reception;
    auto door = DoorKeeper::open(punch.side(punch.hostRouter), reception, { net::IpAddress::any_ipv4() }, 39317);
    REQUIRE(door.has_value());
    (*door)->findAddress();
    CHECK(ShareWorld::eventually([&door] { return (*door)->holepunch()->portsDiffer; }));
}

TEST(share_holepunch_says_when_no_address_server_answers)
{
    PunchWorld punch;
    punch.servers = { "127.0.0.1:39405" };
    RecordingReception reception;
    auto door = DoorKeeper::open(punch.side(punch.hostRouter), reception, { net::IpAddress::any_ipv4() }, 39318);
    REQUIRE(door.has_value());
    (*door)->findAddress();
    CHECK((*door)->holepunch()->address == Holepunch::Address::Asking);

    const net::SocketEndpoint host{ net::IpAddress::loopback_ipv4(), 39318 };
    GuestFlow flow(std::chrono::microseconds(punch.clock.now_microseconds()), true);
    const auto caller = DoorCaller::open(punch.side(punch.guestRouter),
        Invitation{ .host = host, .code = *JoinCode::parse("ABCDEFGH") });
    caller->prepare();
    static_cast<void>(caller->exchange(flow, Note()));
    CHECK(flow.phase() == Phase::Reaching);
    punch.clock.skip(9s);
    static_cast<void>(caller->exchange(flow, Note()));
    CHECK(flow.ending() == Ending::NoAddress);
    CHECK((*door)->holepunch()->address == Holepunch::Address::Unknown);
}

TEST(share_door_lets_a_remote_guest_in_through_an_opened_port)
{
    PunchWorld punch;
    const AddressServer server(punch.world, 39406);
    punch.servers = { "127.0.0.1:39406" };
    punch.hostRouter.forwarded = { 39319 };
    RecordingReception reception;
    auto door = DoorKeeper::open(punch.side(punch.hostRouter), reception, { net::IpAddress::any_ipv4() }, 39319);
    REQUIRE(door.has_value());
    GuestFlow flow(std::chrono::microseconds(punch.clock.now_microseconds()), true);
    const auto caller = DoorCaller::open(punch.side(punch.guestRouter),
        Invitation{ .host = { net::IpAddress::loopback_ipv4(), 39319 }, .code = *JoinCode::parse((*door)->code()) });
    caller->prepare();
    std::optional<Note> heard;
    for (int attempt = 0; attempt < 600 && !heard; ++attempt)
    {
        heard = caller->exchange(flow, Note());
        static_cast<void>(caller->wait(5ms, {}));
    }
    REQUIRE(heard.has_value());
    CHECK(punch.hostRouter.dropped == 0);
}

TEST(share_note_can_say_goodbye)
{
    const Note last = Note::farewell();
    const auto read = Note::decode(last.encode().bytes());
    REQUIRE(read.has_value());
    CHECK(read->isFarewell());
    CHECK(read->text().empty());
    CHECK(!Note::decode(Note().encode().bytes())->isFarewell());
    const std::array<std::byte, 2> noise{ std::byte{ 0xff }, std::byte{ 1 } };
    CHECK(!Note::decode(noise).has_value());
}

TEST(share_door_line_carries_datagrams_between_two_networks)
{
    ShareWorld world;
    const Nonce nonce{ std::byte{ 7 }, std::byte{ 9 } };
    const auto hostLine = std::make_shared<DoorLine>(DoorLine::hostAddress());
    const auto guestLine = std::make_shared<DoorLine>(DoorLine::guestAddress(nonce));
    const auto into = [](const std::shared_ptr<DoorLine>& line, net::IpAddress from) {
        return [line, from](std::span<const std::byte> datagram) {
            const auto read = Datagram::parse(datagram);
            if (!read || !std::holds_alternative<akira::play::share::Carried>(*read))
                return false;
            line->deliver(from, std::get<akira::play::share::Carried>(*read));
            return true;
        };
    };
    hostLine->connect(guestLine->address(), into(guestLine, hostLine->address()));
    guestLine->connect(hostLine->address(), into(hostLine, guestLine->address()));
    akira::play::share::LinedNetwork host(world.environment(), hostLine);
    akira::play::share::LinedNetwork guest(world.environment(), guestLine);
    const auto listed = host.interfaces().enumerate();
    REQUIRE(listed.has_value());
    CHECK(listed->back().address == DoorLine::hostAddress());
    CHECK(!listed->back().lan_adapter);

    auto hostSocket = std::move(host.sockets().create_udp_socket(hostLine->address())).value();
    auto guestSocket = std::move(guest.sockets().create_udp_socket(guestLine->address())).value();
    REQUIRE(hostSocket->bind({ .address = hostLine->address(), .port = 0 }).has_value());
    REQUIRE(guestSocket->bind({ .address = guestLine->address(), .port = 0 }).has_value());
    const auto hostAt = *hostSocket->local_endpoint();
    const auto guestAt = *guestSocket->local_endpoint();
    CHECK(hostAt.port != 0);

    auto poller = std::move(guest.pollers().create_poller()).value();
    const std::array requests{ net::PollRequest{ .pollable = guestSocket.get(), .tag = 5, .interest = net::PollEvent::readable } };
    const auto quiet = poller->wait(requests, 5ms, {});
    REQUIRE(quiet.has_value());
    CHECK(quiet->ready.empty());

    const std::array<std::byte, 3> payload{ std::byte{ 1 }, std::byte{ 2 }, std::byte{ 3 } };
    std::jthread sender([&] {
        std::this_thread::sleep_for(20ms);
        static_cast<void>(hostSocket->send_to(payload, guestAt));
    });
    const auto began = std::chrono::steady_clock::now();
    const auto rang = poller->wait(requests, 5s, {});
    CHECK(std::chrono::steady_clock::now() - began < 2s);
    REQUIRE(rang.has_value());
    REQUIRE(rang->ready.size() == 1);
    CHECK(rang->ready.front().tag == 5);
    std::array<std::byte, 16> buffer;
    const auto received = guestSocket->receive_from(buffer);
    REQUIRE(received.has_value());
    CHECK(received->size == payload.size());
    CHECK(received->source == hostAt);
    CHECK(!guestSocket->receive_from(buffer).has_value());

    CHECK(!guestSocket->send_to(payload, { net::IpAddress::ipv4({ 203, 0, 113, 7 }), 3478 }).has_value());
    guestLine->hangUp();
    CHECK(!guestSocket->send_to(payload, hostAt).has_value());
    REQUIRE(poller->wake().has_value());
    CHECK(poller->wait(requests, 5s, {})->woke);
}

TEST(share_door_carries_a_stream_at_video_rate)
{
    ShareWorld world;
    RecordingReception reception;
    const auto hostLine = std::make_shared<DoorLine>(DoorLine::hostAddress());
    auto opened = DoorKeeper::open(world.environment(), reception, { net::IpAddress::any_ipv4() }, 39331, hostLine);
    REQUIRE(opened.has_value());
    const auto keeper = std::move(*opened);
    Visitor visitor(world, 39331, *JoinCode::parse(keeper->code()));
    REQUIRE(visitor.until([&] { return visitor.heard.has_value(); }));

    akira::play::share::LinedNetwork host(world.environment(), hostLine);
    akira::play::share::LinedNetwork guest(world.environment(), visitor.door->line());
    auto hostSocket = std::move(host.sockets().create_udp_socket(hostLine->address())).value();
    auto guestSocket = std::move(guest.sockets().create_udp_socket(visitor.door->line()->address())).value();
    REQUIRE(hostSocket->bind({ .address = hostLine->address(), .port = 0 }).has_value());
    REQUIRE(guestSocket->bind({ .address = visitor.door->line()->address(), .port = 0 }).has_value());
    const auto guestAt = *guestSocket->local_endpoint();

    static constexpr int frames = 120;
    static constexpr int packetsPerFrame = 40;
    std::atomic<int> sent{ 0 };
    std::jthread video([&] {
        const std::vector<std::byte> packet(1200, std::byte{ 0x5a });
        for (int frame = 0; frame < frames; ++frame)
        {
            for (int each = 0; each < packetsPerFrame; ++each)
                sent += hostSocket->send_to(packet, guestAt).has_value() ? 1 : 0;
            std::this_thread::sleep_for(16ms);
        }
    });
    int arrived = 0;
    std::array<std::byte, 1500> buffer;
    const auto limit = std::chrono::steady_clock::now() + 10s;
    while (arrived < frames * packetsPerFrame && std::chrono::steady_clock::now() < limit)
    {
        static_cast<void>(visitor.door->exchange(visitor.flow, visitor.mine));
        while (const auto received = guestSocket->receive_from(buffer))
            arrived += received->size == 1200 ? 1 : 0;
        static_cast<void>(visitor.door->wait(10ms, {}));
    }
    video.join();
    CHECK(sent == frames * packetsPerFrame);
    CHECK(arrived >= sent * 99 / 100);
}

TEST(share_holepunch_follows_a_host_whose_port_changed_after_it_was_read_out)
{
    PunchWorld punch;
    const AddressServer server(punch.world, 39481);
    punch.servers = { "127.0.0.1:39481" };
    RecordingReception reception;
    auto door = DoorKeeper::open(punch.side(punch.hostRouter), reception, { net::IpAddress::any_ipv4() }, 39482);
    REQUIRE(door.has_value());
    (*door)->findAddress();
    GuestFlow flow(std::chrono::microseconds(punch.clock.now_microseconds()), true);
    Environment open = punch.side(punch.guestRouter);
    const Environment outside{ .lan = punch.world.network, .threading = open.threading, .clock = open.clock,
        .random = open.random, .crypto = open.crypto, .chosen = {}, .stunServers = open.stunServers };
    const auto caller = DoorCaller::open(outside,
        Invitation{ .host = { net::IpAddress::loopback_ipv4(), 39483 }, .code = *JoinCode::parse((*door)->code()) });
    REQUIRE(caller != nullptr);
    caller->prepare();
    std::optional<Note> heard;
    const auto turn = [&](int turns, const std::function<bool()>& reached) {
        for (; turns > 0 && !reached(); --turns)
        {
            if (auto note = caller->exchange(flow, Note()))
                heard = std::move(note);
            static_cast<void>(caller->wait(5ms, {}));
        }
        return reached();
    };
    REQUIRE(turn(400, [&caller] { return caller->ownAddress().has_value(); }));
    (*door)->call(*caller->ownAddress());
    REQUIRE(turn(600, [&heard] { return heard.has_value(); }));
    CHECK(heard->text() == "RCP1:invitation 1");
}
