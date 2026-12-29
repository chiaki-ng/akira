#include "play/ui/share_join.hpp"

#include <utility>

#include "play/share/host_address.hpp"

namespace akira::play::ui {

ShareJoin::ShareJoin(share::ShareDoor& door)
    : door(&door)
{
    state.write(&View::host, door.lastHost());
}

void ShareJoin::submit(const std::string& host, const std::string& port, const std::string& code)
{
    const auto address = share::HostAddress::parse(share::HostAddress::joined(host, port));
    if (!address)
    {
        state.write(&View::problem, std::optional(Problem::Address));
        return;
    }
    std::optional<share::JoinCode> typed = share::JoinCode::parse(code);
    if (!typed)
    {
        state.write(&View::problem, std::optional(Problem::Code));
        return;
    }
    state.set(View{ .host = host, .port = port, .code = code, .problem = std::nullopt });
    door->join(share::Invitation{ .host = *address, .code = std::move(*typed) });
}

}
