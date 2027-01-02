#include "play/share/share_host.hpp"

#include <algorithm>
#include <utility>
#include <variant>

#include "log/log.hpp"
#include "play/share/lined_network.hpp"

namespace akira::play::share {

namespace kakusan = libchiaking::kakusan;

ShareHost::ShareHost(Private, std::shared_ptr<libchiaking::play::Session> session)
    : session(std::move(session))
{
}

ShareHost::~ShareHost()
{
    if (shared)
        sayGoodbye();
    door.reset();
    shared.reset();
}

void ShareHost::sayGoodbye()
{
    std::unique_lock lock(mutex);
    closing = true;
    std::erase_if(present, [this](const Guest& guest) { return !shared->take_back_seat(guest.visit); });
    departed.wait_for(lock, goodbyeLimit, [this] { return present.empty(); });
}

auto ShareHost::open(Environment environment, kakusan::Kakusan kakusan, std::shared_ptr<libchiaking::play::Session> session,
    const std::vector<libchiaking::platform::IpAddress>& places, std::uint16_t port)
    -> std::expected<std::unique_ptr<ShareHost>, Failure>
{
    static constexpr std::uint8_t localSeats = 1;
    const auto rules = kakusan::SharingRules::create(kakusan::SharingRules::most_seats, localSeats);
    auto host = std::make_unique<ShareHost>(Private{}, std::move(session));
    if (!rules)
        return std::unexpected(Failure::NotShareable);
    const auto line = std::make_shared<DoorLine>(DoorLine::hostAddress());
    kakusan.use_network(std::make_shared<LinedNetwork>(environment, line));
    kakusan.use_forwarded_ports(host->forwarded.lister());
    if (!kakusan.use_stun_servers(environment.stunServers))
        log::warning("[SHARE] the address servers were not accepted");
    auto sharing = kakusan.share(host->session->share(), *rules, *host);
    if (!sharing)
    {
        log::error("[SHARE] the stream could not be shared: {}", sharing.error().name());
        return std::unexpected(Failure::NotShareable);
    }
    host->shared = std::move(sharing).value();
    if (const auto tuned = host->shared->tune(kakusan::Tuning{
            .queue_age_min = std::chrono::milliseconds(220),
            .queue_age_max = std::chrono::milliseconds(450),
            .queue_age_round_trips = 8,
            .startup_grace = std::chrono::milliseconds(8000),
            .drop_seconds_to_end = 6,
            .acknowledgement_timeout = std::chrono::milliseconds(5000),
            .queue_bytes = std::size_t{8} * 1024 * 1024,
            .queue_packets = 16384,
            .keyframe_interval = std::chrono::milliseconds(500) });
        !tuned)
        log::warning("[SHARE] could not apply Switch Wi-Fi tuning: {}", tuned.error().name());
    auto opened = DoorKeeper::open(environment, *host, places, port, line);
    if (!opened)
    {
        log::error("[SHARE] the door could not be opened: {}", static_cast<int>(opened.error()));
        return std::unexpected(Failure::Door);
    }
    host->door = std::move(*opened);
    return host;
}

auto ShareHost::named(GuestId id) -> Guest*
{
    const auto found = std::ranges::find(present, id, &Guest::id);
    return found == present.end() ? nullptr : &*found;
}

auto ShareHost::visiting(const kakusan::GuestId& visit) -> Guest*
{
    const auto found = std::ranges::find(present, visit, &Guest::visit);
    return found == present.end() ? nullptr : &*found;
}

auto ShareHost::admit() -> std::expected<GuestId, Turned>
{
    static constexpr std::size_t mostGuests = kakusan::SharingRules::most_seats - 1;
    const std::lock_guard lock(mutex);
    if (closing)
        return std::unexpected(Turned::NotReady);
    if (present.size() >= mostGuests)
        return std::unexpected(Turned::Full);
    const auto invited = shared->invite_player();
    if (!invited)
    {
        log::warning("[SHARE] a guest could not be invited: {}", invited.error().name());
        return std::unexpected(invited.error() == kakusan::Refusal::Kind::no_free_seat ? Turned::Full : Turned::NotReady);
    }
    const GuestId id{ nextId++ };
    present.push_back(Guest{ .id = id, .visit = *invited });
    return id;
}

void ShareHost::received(GuestId id, const Note& note)
{
    const std::lock_guard lock(mutex);
    Guest* guest = named(id);
    if (!guest)
        return;
    if (!guest->replied && !note.text().empty())
    {
        const auto accepted = shared->accept_reply(note.text());
        guest->replied = accepted && *accepted == guest->visit;
        if (guest->replied)
            log::info("[SHARE] guest {} replied", static_cast<std::uint32_t>(id));
        else
            log::warning("[SHARE] the reply of guest {} was not accepted: {}", static_cast<std::uint32_t>(id),
                accepted ? std::string_view("it belongs to another guest") : accepted.error().name());
    }
    if (guest->verified || guest->progress != Progress::verifying)
        return;
    if (const auto code = kakusan::VerificationCode::parse(note.code()))
        guest->verified = shared->verify(guest->visit, *code).has_value();
}

auto ShareHost::noteFor(GuestId id) const -> std::optional<Note>
{
    const std::lock_guard lock(mutex);
    const auto found = std::ranges::find(present, id, &Guest::id);
    if (found == present.end())
        return std::nullopt;
    return found->note.clone();
}

void ShareHost::on_event(SharedSession::Event event)
{
    const std::lock_guard lock(mutex);
    if (const auto* ready = std::get_if<SharedSession::InvitationReady>(&event))
    {
        if (Guest* guest = visiting(ready->guest); guest && !guest->note.write(ready->invitation.text()))
            log::error("[SHARE] an invitation is too long for the door");
    }
    else if (const auto* reading = std::get_if<SharedSession::CodeToReadOut>(&event))
    {
        if (Guest* guest = visiting(reading->guest))
            static_cast<void>(guest->note.writeCode(reading->code.digits()));
    }
    else if (const auto* player = std::get_if<SharedSession::PlayerChanged>(&event))
        changed(player->player);
    else if (const auto* seated = std::get_if<SharedSession::PlayerSeated>(&event))
    {
        if (Guest* guest = visiting(seated->guest))
        {
            guest->seat = seated->seat;
            guest->moving = guest->moving && seated->seat.is_first();
        }
    }
    else if (const auto* stayed = std::get_if<SharedSession::PlayerMoveRefused>(&event))
    {
        if (Guest* guest = visiting(stayed->guest))
            guest->moving = false;
        log::warning("[SHARE] a guest could not move to a seat: {}", stayed->refusal.name());
    }
    else if (const auto* failed = std::get_if<SharedSession::SharingFailed>(&event))
        log::error("[SHARE] sharing failed: {}", failed->refusal.name());
}

void ShareHost::changed(const kakusan::PlayerSummary& player)
{
    Guest* guest = visiting(player.guest);
    if (!guest)
        return;
    log::info("[SHARE] guest {} is at step {}{}", static_cast<std::uint32_t>(guest->id), static_cast<int>(player.progress),
        player.refusal ? std::string(" refused: ") + std::string(player.refusal->name()) : std::string());
    if (player.progress == Progress::gone)
    {
        std::erase_if(present, [id = guest->id](const Guest& each) { return each.id == id; });
        departed.notify_all();
        return;
    }
    guest->progress = player.progress;
    guest->seat = player.console_seat ? player.console_seat : player.reserved_seat;
}

auto ShareHost::step(const Guest& guest) const -> GuestStep
{
    switch (guest.progress)
    {
        case Progress::playing: return guest.moving ? GuestStep::Seating : GuestStep::Playing;
        case Progress::getting_ready: return GuestStep::Seating;
        case Progress::waiting_for_seat: return guest.seating ? GuestStep::Seating : GuestStep::Waiting;
        case Progress::waiting:
        case Progress::connecting:
        case Progress::verifying:
        case Progress::leaving:
        case Progress::gone: break;
    }
    return GuestStep::Connecting;
}

auto ShareHost::guests() const -> std::vector<GuestSummary>
{
    const std::lock_guard lock(mutex);
    std::vector<GuestSummary> shown;
    for (const Guest& guest : present)
        if (guest.progress != Progress::leaving)
            shown.push_back(GuestSummary{ .id = guest.id, .step = step(guest), .seat = guest.seat });
    return shown;
}

auto ShareHost::giveSeat(GuestId id, const kakusan::GuestSeating& seating) -> bool
{
    const std::lock_guard lock(mutex);
    Guest* guest = named(id);
    if (!guest || guest->seating || guest->progress != Progress::waiting_for_seat)
        return false;
    guest->seating = shared->give_seat(guest->visit, seating).has_value();
    return guest->seating;
}

auto ShareHost::reseat(GuestId id, const kakusan::GuestSeating& seating) -> bool
{
    const std::lock_guard lock(mutex);
    Guest* guest = named(id);
    if (!guest || !shared->reseat(guest->visit, seating))
        return false;
    guest->moving = !seating.preferred || !seating.preferred->is_first();
    return true;
}

auto ShareHost::sharesControls(GuestId id) const -> bool
{
    const std::lock_guard lock(mutex);
    const auto found = std::ranges::find(present, id, &Guest::id);
    return found != present.end() && found->progress == Progress::playing && found->seat && found->seat->is_first();
}

void ShareHost::remove(GuestId id)
{
    const std::lock_guard lock(mutex);
    if (const Guest* guest = named(id))
        static_cast<void>(shared->take_back_seat(guest->visit));
}

}
