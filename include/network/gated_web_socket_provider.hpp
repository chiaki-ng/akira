#pragma once

#include <memory>

#include <libchiaking/platform/platform.hpp>

namespace akira::network {

class GatedWebSocketProvider final : public libchiaking::platform::WebSocketProvider {
public:
    explicit GatedWebSocketProvider(libchiaking::platform::WebSocketProvider& inner);

    auto connect(const libchiaking::platform::WebSocketRequest& request, const libchiaking::platform::StopToken& stop)
        -> libchiaking::Expected<std::unique_ptr<libchiaking::platform::WebSocketConnection>,
            libchiaking::platform::WebSocketFailure> override;

private:
    libchiaking::platform::WebSocketProvider& inner;
};

}
