#include "play/ui/share_model.hpp"

#include <algorithm>
#include <utility>

#include "play/share/host_address.hpp"

namespace akira::play::ui {

ShareModel::ShareModel(share::ShareTable& table, const app::Strings& strings)
    : table(&table)
    , strings(&strings)
{
}

void ShareModel::start()
{
    state.write(&View::failure, std::optional<Failure>());
    table->start();
    refresh();
}

void ShareModel::stop()
{
    table->stop();
    greeted.clear();
    arrival = false;
    state.update([](View& view) {
        view.choosing.reset();
        view.failure.reset();
        view.way = Way::None;
    });
    refresh();
}

void ShareModel::outcome(bool succeeded, Failure otherwise)
{
    state.write(&View::failure, succeeded ? std::nullopt : std::optional(otherwise));
}

void ShareModel::tick()
{
    table->settle();
    refresh();
}

auto ShareModel::row(const share::GuestSummary& guest) const -> Row
{
    using share::GuestStep;
    const int player = guest.seat ? static_cast<int>(guest.seat->index()) + 1 : 0;
    switch (guest.step)
    {
        case GuestStep::Waiting:
            return Row{ .guest = guest.id,
                .status = strings->text("akira/share/guest_waiting"),
                .tone = SeatBoard::Tone::Waiting,
                .waiting = true };
        case GuestStep::Playing:
            if (guest.seat && guest.seat->is_first())
                return Row{ .guest = guest.id,
                    .status = strings->text("akira/share/guest_sharing_controls"),
                    .tone = SeatBoard::Tone::Ready,
                    .playing = true,
                    .sharedControls = true };
            return Row{ .guest = guest.id,
                .status = strings->format("akira/share/guest_playing", player),
                .tone = SeatBoard::Tone::Ready,
                .playing = true };
        case GuestStep::Seating:
            return Row{ .guest = guest.id, .status = strings->text("akira/share/guest_seating"), .tone = SeatBoard::Tone::Waiting };
        case GuestStep::Connecting: break;
    }
    return Row{ .guest = guest.id, .status = strings->text("akira/share/guest_connecting") };
}

void ShareModel::refresh()
{
    View next = state.get();
    next.phase = table->phase();
    next.hosting = table->hosting();
    if (next.phase == share::ShareTable::Phase::Failed)
        next.failure = Failure::Start;
    next.rows.clear();
    next.profiles.clear();
    const std::vector<share::GuestSummary> guests = table->guests();
    for (const share::GuestSummary& guest : guests)
    {
        next.rows.push_back(row(guest));
        if (guest.step == share::GuestStep::Waiting && greeted.insert(guest.id).second)
            arrival = true;
    }
    if (next.choosing && !std::ranges::contains(guests, *next.choosing, &share::GuestSummary::id))
        next.choosing.reset();
    if (next.choosing)
        for (const CouchProfileChoice& offered : table->profileChoices())
            next.profiles.push_back(Profile{ .id = offered.profileId, .label = table->maskedName(offered.label) });
    state.set(std::move(next));
}

void ShareModel::useHolepunch()
{
    table->findAddress();
    state.update([](View& view) {
        view.way = Way::Holepunch;
        view.failure.reset();
    });
    refresh();
}

void ShareModel::usePort()
{
    table->openPort();
    state.update([](View& view) {
        view.way = Way::Port;
        view.failure.reset();
    });
    refresh();
}

void ShareModel::call(const std::string& address, const std::string& port)
{
    outcome(table->call(share::HostAddress::joined(address, port)), Failure::GuestAddress);
    refresh();
}

void ShareModel::hangUp()
{
    table->hangUp();
    refresh();
}

void ShareModel::giveSeat(share::GuestId guest)
{
    if (table->ps5())
        state.write(&View::choosing, std::optional(guest));
    else
        outcome(table->giveSeat(guest, std::nullopt), Failure::Seat);
    refresh();
}

void ShareModel::chooseProfile(accounts::ProfileId profile)
{
    const std::optional<share::GuestId> guest = state.get().choosing;
    if (!guest)
        return;
    outcome(table->giveSeat(*guest, profile), Failure::Seat);
    state.write(&View::choosing, std::optional<share::GuestId>());
    refresh();
}

void ShareModel::giveSharedControls(share::GuestId guest)
{
    outcome(table->giveSharedControls(guest), Failure::Seat);
    refresh();
}

void ShareModel::chooseSharedControls()
{
    const std::optional<share::GuestId> guest = state.get().choosing;
    if (!guest)
        return;
    outcome(table->giveSharedControls(*guest), Failure::Seat);
    state.write(&View::choosing, std::optional<share::GuestId>());
    refresh();
}

void ShareModel::remove(share::GuestId guest)
{
    table->remove(guest);
    refresh();
}

auto ShareModel::back() -> bool
{
    if (!state.get().choosing)
        return false;
    state.write(&View::choosing, std::optional<share::GuestId>());
    refresh();
    return true;
}

}
