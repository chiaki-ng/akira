#include "app/arisa/couch_bridge.hpp"

#include <utility>

#include "accounts/account_settings.hpp"
#include "app/app_settings.hpp"
#include "app/ui_dispatcher.hpp"
#include "log/log.hpp"
#include "platform/pads/pad_art.hpp"
#include "play/connection.hpp"
#include "play/couch_seats.hpp"

namespace akira::app::arisa {

CouchBridge::CouchBridge(play::CouchSeats& seats, const accounts::AccountSettings& accounts, const AppSettings& app,
    UiDispatcher& dispatcher)
    : seats(seats)
    , accounts(accounts)
    , app(app)
    , dispatcher(dispatcher)
{
}

CouchBridge::~CouchBridge()
{
    *alive = false;
    seats.setOnCouchJoined(nullptr);
    seats.setOnPadArrived(nullptr);
    seats.setOnCouchDisconnected(nullptr);
}

void CouchBridge::follow(Events followed)
{
    events = std::move(followed);
    seats.setOnCouchJoined([this, guard = alive](HidNpadIdType npad, std::uint8_t slot) {
        const std::optional<libchiaking::controllers::SeatNumber> seat = libchiaking::controllers::SeatNumber::create(slot);
        if (!seat)
            return;
        dispatcher.post([this, guard, npad, seat = *seat] {
            if (*guard && events.joined)
                events.joined(idOf(npad), seat);
        });
    });
    seats.setOnPadArrived([this, guard = alive](HidNpadIdType npad) {
        dispatcher.post([this, guard, npad] {
            if (*guard && events.arrived)
                events.arrived(idOf(npad));
        });
    });
    seats.setOnCouchDisconnected([this, guard = alive](HidNpadIdType, std::uint8_t slot) {
        const std::optional<libchiaking::controllers::SeatNumber> seat = libchiaking::controllers::SeatNumber::create(slot);
        if (!seat)
            return;
        dispatcher.post([this, guard, seat = *seat] {
            if (!*guard)
                return;
            log::info("[COUCH] player {} disconnected their pad", seat.index() + 1);
            removePlayer(seat);
        });
    });
}

void CouchBridge::attach(std::weak_ptr<play::Connection> connection, bool ps5)
{
    session = std::move(connection);
    console5 = ps5;
}

void CouchBridge::detach()
{
    seats.cancelCouchJoin();
    session.reset();
}

auto CouchBridge::connection() const -> std::shared_ptr<play::Connection>
{
    return session.lock();
}

auto CouchBridge::kindOf(const platform::PadDescription& pad) -> PadKind
{
    return pad.kind == platform::PadPathKind::JoyCon ? PadKind::JoyCon : PadKind::SwitchPro;
}

auto CouchBridge::describe(const platform::PadDescription& pad, const std::map<HidNpadIdType, std::uint8_t>& roster) const
    -> Pad
{
    Pad made{
        .id = idOf(pad.npad),
        .label = pad.label,
        .kind = kindOf(pad),
        .art = platform::PadArt::path(pad),
        .handheld = pad.npad == HidNpadIdType_Handheld,
        .player = static_cast<int>(pad.npad) + 1,
        .touchpad = pad.caps.touchpad,
        .triggers = pad.caps.analog_triggers,
        .motion = pad.caps.gyro,
        .batteries = seats.batteryLevels(pad),
        .vendor = pad.vendor_id,
        .product = pad.product_id,
        .claimable = seats.isClaimableNpad(pad.npad),
        .primary = seats.CouchPadIndexForController(pad.npad) == 0,
    };
    if (const auto seated = roster.find(pad.npad); seated != roster.end())
        made.seat = libchiaking::controllers::SeatNumber::create(seated->second);
    return made;
}

auto CouchBridge::pads() const -> std::vector<Pad>
{
    const std::map<HidNpadIdType, std::uint8_t> roster = seats.couchRoster();
    std::vector<Pad> listed;
    for (const platform::PadDescription& pad : seats.describePads())
        listed.push_back(describe(pad, roster));
    return listed;
}

void CouchBridge::choosePrimary(play::PadId pad)
{
    log::info("[COUCH] primary pad is npad {}", static_cast<std::uint32_t>(pad));
    seats.selectNpad(npadOf(pad));
}

void CouchBridge::watch(::arisa::runtime::ButtonCapture taken)
{
    capture.emplace(std::move(taken));
}

void CouchBridge::unwatch()
{
    capture.reset();
}

auto CouchBridge::picking(play::PadId pad) -> bool
{
    return capture && seats.holdsPickCombo(npadOf(pad));
}

auto CouchBridge::seat(libchiaking::controllers::SeatNumber slot) const -> play::CouchSeat
{
    if (const auto live = connection())
        return live->couchSeat(slot);
    return {};
}

auto CouchBridge::profileChoices(libchiaking::controllers::SeatNumber slot) const -> std::vector<play::CouchProfileChoice>
{
    if (const auto live = connection())
        return live->couchProfileChoices(slot);
    return {};
}

auto CouchBridge::accountLabel(libchiaking::controllers::SeatNumber slot) const -> std::string
{
    std::string account;
    if (slot.is_first())
    {
        if (const std::optional<accounts::Profile> active = accounts.activeProfile(); active && active->account)
            account = active->label();
    }
    else if (const auto live = connection())
        account = live->couchSeat(slot).accountLabel;
    return account.empty() ? account : app.maskAccountName(account);
}

auto CouchBridge::maskedName(const std::string& name) const -> std::string
{
    return app.maskAccountName(name);
}

auto CouchBridge::slotFree() const -> bool
{
    const auto live = connection();
    return live && live->couchSlotAvailable();
}

void CouchBridge::beginClaim()
{
    seats.beginCouchJoin();
}

void CouchBridge::cancelClaim()
{
    seats.cancelCouchJoin();
}

void CouchBridge::tickClaim()
{
    seats.tickCouchClaim();
}

auto CouchBridge::claimProgress() const -> float
{
    return seats.couchClaimProgress();
}

void CouchBridge::resolveArrival()
{
    seats.resolvePadArrival();
}

auto CouchBridge::addPlayer(libchiaking::controllers::SeatNumber slot, std::optional<accounts::ProfileId> profile) -> bool
{
    const auto live = connection();
    return live && live->addPlayer(slot, profile);
}

void CouchBridge::removePlayer(libchiaking::controllers::SeatNumber slot)
{
    if (const auto live = connection())
        live->removePlayer(slot);
}

void CouchBridge::release(play::PadId pad)
{
    seats.couchLeave(npadOf(pad));
}

void CouchBridge::sendPasscode(libchiaking::controllers::SeatNumber slot, libchiaking::AccessCode passcode)
{
    if (const auto live = connection())
        live->sendSeatPasscode(slot, std::move(passcode));
}

}
