#include "play/share/share_guest.hpp"

#include <string>
#include <utility>
#include <variant>

#include "log/log.hpp"
#include "play/sample_cadence.hpp"
#include "play/share/host_address.hpp"
#include "play/share/lined_network.hpp"

namespace akira::play::share {

namespace kakusan = libchiaking::kakusan;
namespace platform = libchiaking::platform;

ShareGuest::ShareGuest(Environment environment, kakusan::Kakusan kakusan, GuestStage& stage,
    std::weak_ptr<ShareGuestListener> listener, app::UiDispatcher& dispatcher)
    : environment(environment)
    , kakusan(std::move(kakusan))
    , stage(stage)
    , listener(std::move(listener))
    , dispatcher(dispatcher)
    , flow(GuestFlow::Time(static_cast<std::int64_t>(environment.clock.now_microseconds())))
{
}

ShareGuest::~ShareGuest()
{
    living.reset();
    thread = platform::Thread{};
    if (visiting && (phase() == Phase::Connecting || !visiting->leave()))
        visiting->cancel();
    visitThread = platform::Thread{};
}

auto ShareGuest::open(Invitation invitation) -> bool
{
    flow = GuestFlow(GuestFlow::Time(static_cast<std::int64_t>(environment.clock.now_microseconds())), !environment.stunServers.empty());
    door = DoorCaller::open(environment, std::move(invitation));
    if (!door)
        return false;
    running.store(true, std::memory_order_release);
    auto started = platform::Thread::start(environment.threading, "share-link", platform::ThreadRole::session,
        [this](const platform::StopToken& stop) { run(stop); });
    if (!started)
    {
        running.store(false, std::memory_order_release);
        return false;
    }
    thread = std::move(started).value();
    return true;
}

void ShareGuest::leave(bool)
{
    static_cast<void>(thread.request_stop());
}

auto ShareGuest::phase() const -> Phase
{
    const std::lock_guard lock(mutex);
    return flow.phase();
}

void ShareGuest::post(std::function<void(ShareGuestListener&)> work)
{
    dispatcher.post([alive = std::weak_ptr<const bool>(living), to = listener, work = std::move(work)] {
        if (alive.expired())
            return;
        if (const auto target = to.lock())
            work(*target);
    });
}

void ShareGuest::run(const platform::StopToken& stop)
{
    visitDoor(stop);
    running.store(false, std::memory_order_release);
    std::optional<GuestFlow::Ending> ending;
    {
        const std::lock_guard lock(mutex);
        ending = flow.ending();
    }
    if (!ending || stop.stop_requested())
        return;
    log::info("[SHARE] the visit ended: {}", static_cast<int>(*ending));
    post([ending = *ending](ShareGuestListener& to) { to.onHostGone(ending); });
}

void ShareGuest::introduce()
{
    const GuestFlow::Time now(static_cast<std::int64_t>(environment.clock.now_microseconds()));
    if (!opened)
        opened = now;
    if (const auto address = door->ownAddress(); address && phase() == Phase::Reaching && now - *opened >= revealAfter)
    {
        std::string own = HostAddress::withPort(*address);
        if (own != shownAddress)
        {
            shownAddress = own;
            post([own = std::move(own)](ShareGuestListener& to) { to.onHostSilent(own); });
        }
    }
    if (!reached && phase() != Phase::Reaching)
    {
        reached = true;
        post([](ShareGuestListener& to) { to.onHostReached(); });
    }
}

void ShareGuest::visitDoor(const platform::StopToken& stop)
{
    platform::Thread pads;
    door->prepare();
    while (!stop.stop_requested())
    {
        std::optional<Note> heard;
        {
            const std::lock_guard lock(mutex);
            if (flow.phase() == Phase::Ended)
                return;
            heard = door->exchange(flow, mine);
            if (flow.phase() == Phase::Playing && !pads.joinable() && !startPads(pads))
                flow.end(GuestFlow::Ending::Failed);
        }
        introduce();
        if (heard)
            act(*heard);
        if (!door->wait(doorWait, stop))
        {
            const std::lock_guard lock(mutex);
            flow.end(GuestFlow::Ending::Failed);
        }
    }
}

auto ShareGuest::startPads(platform::Thread& pads) -> bool
{
    auto started = platform::Thread::start(environment.threading, "share-pads", platform::ThreadRole::input,
        [this](const platform::StopToken& stop) { sendPad(stop); });
    if (!started)
        return false;
    pads = std::move(started).value();
    return true;
}

void ShareGuest::sendPad(const platform::StopToken& stop)
{
    platform::Sleeper sleeper(environment.threading, environment.clock);
    libchiaking::controllers::ControllerInput pad;
    pad.set_idle();
    while (!stop.stop_requested() && phase() == Phase::Playing)
    {
        if (inputSuppressed.load(std::memory_order_acquire))
        {
            stage.releasePad();
            pad.set_idle();
        }
        else
            stage.readPad(pad);
        static_cast<void>(visiting->send(pad.state()));
        if (!sleeper.sleep_for(std::chrono::duration_cast<std::chrono::microseconds>(InputPollPeriod), stop))
            return;
    }
}

void ShareGuest::act(const Note& note)
{
    if (note.isFarewell())
    {
        const std::lock_guard lock(mutex);
        if (flow.exchanging())
            flow.end(GuestFlow::Ending::NoPath);
        return;
    }
    if (!visiting)
    {
        if (note.text().empty())
            return;
        log::info("[SHARE] the host sent an invitation");
        if (const auto begun = visit(note.text()); !begun)
        {
            const std::lock_guard lock(mutex);
            flow.end(begun.error());
        }
        return;
    }
    const std::lock_guard lock(mutex);
    if (!verifying || verified)
        return;
    if (const auto code = kakusan::VerificationCode::parse(note.code()))
        verified = visiting->verify(*code).has_value();
}

auto ShareGuest::visit(std::string_view invitation) -> std::expected<void, GuestFlow::Ending>
{
    auto read = kakusan.read(invitation);
    if (!read)
    {
        log::error("[SHARE] the invitation could not be read: {}", read.error().name());
        return std::unexpected(endingOf(read.error()));
    }
    stream.ps5 = read->summary().stream_protocol >= firstPs5Protocol;
    kakusan.use_network(std::make_shared<LinedNetwork>(environment, door->line()));
    kakusan.use_forwarded_ports({});
    if (!kakusan.use_stun_servers(environment.stunServers))
        log::warning("[SHARE] the address servers were not accepted");
    auto joined = kakusan.join(std::move(read).value(), GuestVisit::Ports{ .observer = *this, .media = *this });
    if (!joined)
    {
        log::error("[SHARE] the visit could not be prepared: {}", joined.error().name());
        return std::unexpected(endingOf(joined.error()));
    }
    {
        const std::lock_guard lock(mutex);
        if (!flow.invited(GuestFlow::Time(static_cast<std::int64_t>(environment.clock.now_microseconds()))))
            return std::unexpected(GuestFlow::Ending::Failed);
    }
    visiting = std::move(joined).value();
    auto started = platform::Thread::start(environment.threading, "share-visit", platform::ThreadRole::session,
        [this](const platform::StopToken&) { settle(visiting->run()); });
    if (!started)
        return std::unexpected(GuestFlow::Ending::Failed);
    visitThread = std::move(started).value();
    return {};
}

void ShareGuest::settle(const kakusan::VisitOutcome& outcome)
{
    log::info("[SHARE] visit outcome {}: {}", outcome.code(), outcome.message());
    const std::lock_guard lock(mutex);
    flow.end(endingOf(outcome));
}

auto ShareGuest::endingOf(const kakusan::VisitOutcome& outcome) const -> GuestFlow::Ending
{
    if (const auto refusal = outcome.refusal())
        return endingOf(*refusal);
    if (outcome.succeeded())
        return ended ? endingOf(*ended) : GuestFlow::Ending::HostStopped;
    return GuestFlow::Ending::Failed;
}

auto ShareGuest::endingOf(kakusan::Refusal refusal) -> GuestFlow::Ending
{
    using Kind = kakusan::Refusal::Kind;
    switch (refusal.kind())
    {
        case Kind::unreachable: return GuestFlow::Ending::Unreachable;
        case Kind::no_free_seat: return GuestFlow::Ending::Full;
        case Kind::console_refused_seat: return GuestFlow::Ending::SeatRefused;
        case Kind::session_ended: return GuestFlow::Ending::HostStopped;
        case Kind::expired: return GuestFlow::Ending::ClocksDiffer;
        case Kind::timed_out:
        case Kind::connection_too_slow: return GuestFlow::Ending::HostLost;
        default: return GuestFlow::Ending::Failed;
    }
}

auto ShareGuest::endingOf(kakusan::EndReason reason) -> GuestFlow::Ending
{
    using Kind = kakusan::EndReason::Kind;
    switch (reason.kind())
    {
        case Kind::left:
        case Kind::session_ended: return GuestFlow::Ending::HostStopped;
        case Kind::no_seat: return GuestFlow::Ending::SeatRefused;
        case Kind::timed_out:
        case Kind::connection_lost: return GuestFlow::Ending::HostLost;
        case Kind::protocol: break;
    }
    return GuestFlow::Ending::Failed;
}

void ShareGuest::on_event(GuestVisit::Event event)
{
    const std::lock_guard lock(mutex);
    if (const auto* ready = std::get_if<GuestVisit::ReplyReady>(&event))
    {
        if (mine.write(ready->reply.text()))
            log::info("[SHARE] the reply is on its way to the host");
        else
            log::error("[SHARE] the reply is too long for the door");
    }
    else if (const auto* reading = std::get_if<GuestVisit::CodeToReadOut>(&event))
        static_cast<void>(mine.writeCode(reading->code.digits()));
    else if (const auto* change = std::get_if<GuestVisit::VisitChanged>(&event))
    {
        log::info("[SHARE] the visit is at step {}", static_cast<int>(change->progress));
        verifying = change->progress == kakusan::Progress::verifying;
        if (change->ended)
            ended = change->ended;
        flow.progressed(change->progress);
        if (change->progress == kakusan::Progress::waiting_for_seat)
            post([](ShareGuestListener& to) { to.onSeatAwaited(); });
    }
}

void ShareGuest::on_stream_description(const libchiaking::media::StreamDescription& description)
{
    stream.description = description;
    if (stageReady.load(std::memory_order_acquire))
        stage.describeStream(description);
}

auto ShareGuest::on_video(const libchiaking::media::VideoUnit& unit) -> libchiaking::media::VideoResult
{
    if (stageReady.load(std::memory_order_acquire))
        return stage.submitVideo(unit);
    if (!std::exchange(announced, true))
    {
        stream.hevc = unit.hevc();
        stream.width = unit.width();
        stream.height = unit.height();
        post([arrived = stream](ShareGuestListener& to) { to.onHostStream(arrived); });
    }
    return { libchiaking::media::VideoVerdict::dropped, 0 };
}

auto ShareGuest::on_audio(const libchiaking::media::AudioUnit& unit) -> libchiaking::media::AudioResult
{
    const bool format = unit.kind == libchiaking::media::AudioUnit::Kind::format;
    if (!stageReady.load(std::memory_order_acquire))
    {
        if (format)
            earlyFormat = unit;
        return {};
    }
    if (const auto early = std::exchange(earlyFormat, std::nullopt); early && !format)
        static_cast<void>(stage.submitAudio(*early));
    return stage.submitAudio(unit);
}

void ShareGuest::on_feedback(const libchiaking::controllers::ControllerFeedback& feedback)
{
    if (stageReady.load(std::memory_order_acquire))
        stage.feel(feedback);
}

}
