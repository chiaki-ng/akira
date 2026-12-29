#include "play/share/guest_flow.hpp"

namespace akira::play::share {

GuestFlow::GuestFlow(Time now, bool remote)
    : since(now)
    , remote(remote)
{
}

auto GuestFlow::challenged(Time now) -> bool
{
    if (current != Phase::Reaching)
        return false;
    current = Phase::Knocking;
    since = now;
    return true;
}

auto GuestFlow::invited(Time now) -> bool
{
    if (current != Phase::Knocking)
        return false;
    current = Phase::Connecting;
    since = now;
    return true;
}

void GuestFlow::progressed(Progress progress)
{
    if (current == Phase::Connecting && progress == Progress::waiting_for_seat)
        current = Phase::Waiting;
    if ((current == Phase::Connecting || current == Phase::Waiting) && progress == Progress::playing)
        current = Phase::Playing;
}

void GuestFlow::refused(Refusal reason)
{
    if (current == Phase::Reaching || current == Phase::Knocking)
        end(reason == Refusal::Full ? Ending::Full : Ending::WrongCode);
}

void GuestFlow::end(Ending reason)
{
    if (current == Phase::Ended)
        return;
    current = Phase::Ended;
    ended = reason;
}

void GuestFlow::tick(Time now)
{
    if (current == Phase::Reaching && now - since >= (remote ? Time(remoteLimit) : Time(reachLimit)))
        end(remote ? Ending::HolepunchFailed : Ending::Unreachable);
    if (current == Phase::Knocking && now - since >= knockLimit)
        end(Ending::HostLost);
    if (current == Phase::Connecting && now - since >= connectLimit)
        end(Ending::NoPath);
}

}
