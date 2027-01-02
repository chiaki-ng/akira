#include "app/arisa/share_bridge.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

#include "app/app_settings.hpp"
#include "consoles/discovery_manager.hpp"
#include "log/log.hpp"
#include "network/public_address.hpp"
#include "network/wireguard_manager.hpp"
#include "play/chiaki_core.hpp"
#include "play/connection.hpp"
#include "play/share/host_address.hpp"

namespace akira::app::arisa {

using play::share::GuestStep;
using play::share::GuestSummary;

ShareBridge::ShareBridge(Services& services)
    : services(services)
{
}

ShareBridge::~ShareBridge()
{
    stop();
    for (std::future<Opened>& left : abandoned)
        left.wait();
}

auto ShareBridge::environment(Services& services) -> play::share::Environment
{
    play::ChiakiCore& core = services.core;
    return play::share::Environment{ .lan = core.network(),
        .threading = core.threading(),
        .clock = core.clock(),
        .random = core.random(),
        .crypto = core.crypto() };
}

auto ShareBridge::addressServers() -> std::vector<std::string>
{
    return { "stun.moonlight-stream.org:3478", "stun.l.google.com:19302" };
}

auto ShareBridge::guestEnvironment(Services& services, const libchiaking::platform::IpAddress& host) -> play::share::Environment
{
    play::share::Environment made = environment(services);
    const auto nearby = network::RoutingNetworkProvider::Prefix::parse(services.discovery.getLocalSubnetCidr());
    if (nearby && nearby->contains(host))
        return made;
    if (const auto interfaces = made.lan.interfaces().enumerate())
    {
        for (const auto& iface : *interfaces)
        {
            if (!iface.loopback && iface.address.is_ipv4() && iface.ipv4_prefix_length && *iface.ipv4_prefix_length > 0)
            {
                const auto prefix = network::RoutingNetworkProvider::Prefix::parse(
                    libchiaking::platform::to_string(iface.address) + "/" + std::to_string(*iface.ipv4_prefix_length));
                if (prefix && prefix->contains(host))
                    return made;
            }
        }
    }
    if (services.wireGuard.carries(host))
    {
        made.chosen = services.wireGuard.sharedNetwork();
        made.tunnel = services.wireGuard.tunnelAddress();
    }
    else if (network::PublicAddress::reachable(host))
        made.stunServers = addressServers();
    return made;
}

void ShareBridge::attach(std::weak_ptr<play::Connection> connection, bool ps5)
{
    session = std::move(connection);
    console5 = ps5;
}

void ShareBridge::detach()
{
    stop();
    session.reset();
}

void ShareBridge::dismiss(libchiaking::controllers::SeatNumber seat)
{
    const auto found = std::ranges::find_if(held, [seat](const auto& entry) { return entry.second == seat; });
    if (found == held.end())
        return;
    const play::share::GuestId guest = found->first;
    if (!host || !host->sharesControls(guest) || !giveSharedControls(guest))
        remove(guest);
}

auto ShareBridge::places() const -> std::vector<libchiaking::platform::IpAddress>
{
    std::vector<libchiaking::platform::IpAddress> found{ libchiaking::platform::IpAddress::any_ipv4() };
    if (const auto tunnel = services.wireGuard.tunnelAddress())
        found.push_back(*tunnel);
    return found;
}

auto ShareBridge::phase() const -> Phase
{
    if (host)
        return Phase::Open;
    if (opening.valid())
        return Phase::Opening;
    return failed ? Phase::Failed : Phase::Idle;
}

auto ShareBridge::hosting() const -> std::optional<Hosting>
{
    if (!host)
        return std::nullopt;
    Hosting shown{ .code = host->code(), .network = localAddress, .tunnel = tunnelAddress };
    shown.holepunch = host->holepunch();
    if (!routerPorts)
        return shown;
    shown.port = Port::Asking;
    const network::RouterPorts::State state = routerPorts->state();
    if (const auto* open = std::get_if<network::RouterPorts::Opened>(&state))
    {
        shown.port = Port::Open;
        shown.address = play::share::HostAddress::shown(open->door);
    }
    else if (const auto* refusal = std::get_if<network::RouterPorts::Refusal>(&state))
    {
        shown.port = *refusal == network::RouterPorts::Refusal::SharedAddress ? Port::SharedAddress : Port::Closed;
        if (const auto address = manualAddress())
            shown.address = libchiaking::platform::to_string(*address);
    }
    return shown;
}

auto ShareBridge::manualAddress() const -> std::optional<libchiaking::platform::IpAddress>
{
    if (!host || !routerPorts)
        return std::nullopt;
    const network::RouterPorts::State state = routerPorts->state();
    const auto* refusal = std::get_if<network::RouterPorts::Refusal>(&state);
    if (!refusal || *refusal == network::RouterPorts::Refusal::SharedAddress)
        return std::nullopt;
    const auto punch = host->holepunch();
    return punch && punch->seen ? std::optional(punch->seen->address) : std::nullopt;
}

void ShareBridge::forwardPorts()
{
    using play::share::Datagram;
    if (!routerPorts)
        return;
    const network::RouterPorts::State state = routerPorts->state();
    if (const auto* open = std::get_if<network::RouterPorts::Opened>(&state))
        host->usePorts(open->guests);
    else if (const auto address = manualAddress())
    {
        play::share::ForwardedPorts::List forwarded;
        for (std::uint16_t port = Datagram::firstGuestPort; port <= Datagram::lastGuestPort; ++port)
            forwarded.push_back({ .local = port, .seen = { .address = *address, .port = port } });
        host->usePorts(std::move(forwarded));
    }
}

void ShareBridge::start()
{
    if (host || opening.valid())
        return;
    failed = true;
    const auto live = session.lock();
    const auto running = live ? live->running() : nullptr;
    if (!running || !services.core.opened())
        return;
    auto kakusan = services.core.chiaki().kakusan();
    if (!kakusan)
    {
        log::error("[SHARE] sharing is unavailable: {}", libchiaking::kakusan::Kakusan::name(kakusan.error()));
        return;
    }
    failed = false;
    localAddress = services.discovery.getLocalAddress().value_or(std::string());
    const auto tunnel = services.wireGuard.tunnelAddress();
    tunnelAddress = tunnel ? libchiaking::platform::to_string(*tunnel) : std::string();
    play::share::Environment surroundings = environment(services);
    surroundings.chosen = services.wireGuard.sharedNetwork();
    surroundings.stunServers = addressServers();
    auto result = std::make_shared<std::promise<Opened>>();
    opening = result->get_future();
    services.dispatcher.runOnWorker([result, running, surroundings = std::move(surroundings),
                                        kakusan = std::move(kakusan).value(), places = places()] {
        result->set_value(play::share::ShareHost::open(surroundings, kakusan, running, places));
    });
}

auto ShareBridge::finished(const std::future<Opened>& opening) -> bool
{
    return opening.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

void ShareBridge::takeOpened()
{
    std::erase_if(abandoned, finished);
    if (!opening.valid() || !finished(opening))
        return;
    Opened opened = opening.get();
    if (!opened)
    {
        failed = true;
        return;
    }
    host = std::move(*opened);
    if (const auto live = session.lock())
        live->setSharedInput([sharing = host.get()] { return sharing->sharedControllerState(); });
    log::info("[SHARE] sharing started");
}

void ShareBridge::findAddress()
{
    if (host)
        host->findAddress();
}

auto ShareBridge::call(const std::string& guestAddress) -> bool
{
    const auto guest = play::share::HostAddress::parseWithPort(guestAddress);
    if (!host || !guest || !network::PublicAddress::reachable(guest->address))
        return false;
    host->call(*guest);
    return true;
}

void ShareBridge::hangUp()
{
    if (host)
        host->hangUp();
}

void ShareBridge::openPort()
{
    if (!host || routerPorts)
        return;
    host->findAddress();
    routerPorts = std::make_unique<network::RouterPorts>(services.core.gateway(), services.core.threading(),
        play::share::Datagram::port, play::share::Datagram::mostGuests);
}

void ShareBridge::stop()
{
    failed = false;
    if (opening.valid())
        abandoned.push_back(std::exchange(opening, {}));
    if (!host)
        return;
    const auto live = session.lock();
    if (live)
        live->setSharedInput({});
    routerPorts.reset();
    host.reset();
    if (live)
        for (const auto& [guest, slot] : held)
            live->releaseGuestSeat(slot);
    held.clear();
    log::info("[SHARE] sharing stopped");
}

void ShareBridge::settle()
{
    takeOpened();
    const auto live = session.lock();
    if (!host || !live)
        return;
    forwardPorts();
    const std::vector<GuestSummary> present = host->guests();
    std::erase_if(held, [&live, &present](auto& entry) {
        const auto guest = std::ranges::find(present, entry.first, &GuestSummary::id);
        if (guest == present.end())
        {
            live->releaseGuestSeat(entry.second);
            return true;
        }
        if (guest->step != GuestStep::Playing)
            return false;
        if (guest->seat && guest->seat->is_first() && !entry.second.is_first())
        {
            live->releaseGuestSeat(entry.second);
            entry.second = *guest->seat;
        }
        live->guestSeated(entry.second);
        return false;
    });
    if (console5)
        return;
    for (const GuestSummary& guest : present)
        if (guest.step == GuestStep::Waiting)
            static_cast<void>(giveSeat(guest.id, std::nullopt));
}

auto ShareBridge::guests() const -> std::vector<GuestSummary>
{
    return host ? host->guests() : std::vector<GuestSummary>();
}

auto ShareBridge::profileChoices() const -> std::vector<play::CouchProfileChoice>
{
    const auto live = session.lock();
    return live ? live->guestProfileChoices() : std::vector<play::CouchProfileChoice>();
}

auto ShareBridge::maskedName(const std::string& name) const -> std::string
{
    return services.appSettings.maskAccountName(name);
}

auto ShareBridge::giveSeat(play::share::GuestId guest, std::optional<accounts::ProfileId> profile) -> bool
{
    const auto live = session.lock();
    if (!host || !live)
        return false;
    if (const auto existing = held.find(guest); existing != held.end() && !existing->second.is_first())
        return false;
    const auto seating = live->holdGuestSeat(profile);
    if (!seating || !seating->preferred)
        return false;
    if (!place(guest, *seating))
    {
        live->releaseGuestSeat(*seating->preferred);
        return false;
    }
    return true;
}

auto ShareBridge::giveSharedControls(play::share::GuestId guest) -> bool
{
    const auto live = session.lock();
    if (!host || !live)
        return false;
    const auto existing = held.find(guest);
    const auto previous = existing == held.end() ? std::nullopt : std::optional(existing->second);
    if (previous && previous->is_first())
        return true;
    if (!place(guest, live->sharedControlsSeating()))
        return false;
    if (previous)
        live->releaseGuestSeat(*previous);
    return true;
}

auto ShareBridge::place(play::share::GuestId guest, const libchiaking::kakusan::GuestSeating& seating) -> bool
{
    const bool placed = held.contains(guest) ? host->reseat(guest, seating) : host->giveSeat(guest, seating);
    if (placed)
        held.insert_or_assign(guest, *seating.preferred);
    return placed;
}

void ShareBridge::remove(play::share::GuestId guest)
{
    if (host)
        host->remove(guest);
}

}
