#include "network/gated_web_socket_provider.hpp"

#include "log/log.hpp"
#include "network/sony_gate.hpp"

namespace akira::network {

namespace platform = libchiaking::platform;

GatedWebSocketProvider::GatedWebSocketProvider(platform::WebSocketProvider& inner)
    : inner(inner)
{
}

auto GatedWebSocketProvider::connect(const platform::WebSocketRequest& request, const platform::StopToken& stop)
    -> libchiaking::Expected<std::unique_ptr<platform::WebSocketConnection>, platform::WebSocketFailure>
{
    if (SonyGate::refusesUrl(request.url.view()))
    {
        log::info("[NET] legacy profile: refused a core websocket to Sony");
        return libchiaking::unexpected(platform::WebSocketError::unsupported);
    }
    return inner.connect(request, stop);
}

}
