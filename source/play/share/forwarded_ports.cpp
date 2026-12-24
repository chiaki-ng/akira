#include "play/share/forwarded_ports.hpp"

#include <utility>

namespace akira::play::share {

void ForwardedPorts::set(List ports)
{
    const std::lock_guard lock(shared->mutex);
    shared->ports = std::move(ports);
}

auto ForwardedPorts::lister() const -> libchiaking::kakusan::ForwardedPorts
{
    return [held = shared] {
        const std::lock_guard lock(held->mutex);
        return held->ports;
    };
}

}
