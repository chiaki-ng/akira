#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <variant>
#include <vector>

#include <libchiaking/kakusan.hpp>
#include <libchiaking/platform/platform.hpp>

namespace akira::network {

class RouterPorts {
public:
    enum class Refusal { NoRouter, Declined, SharedAddress };

    struct Asking {
        friend bool operator==(const Asking&, const Asking&) = default;
    };

    struct Opened {
        libchiaking::platform::SocketEndpoint door;
        std::vector<libchiaking::kakusan::ForwardedPort> guests;

        friend bool operator==(const Opened&, const Opened&) = default;
    };

    using State = std::variant<Asking, Opened, Refusal>;

    RouterPorts(libchiaking::platform::GatewayProvider* gateway, libchiaking::platform::ThreadingProvider& threading,
        std::uint16_t door, std::uint16_t guests);
    ~RouterPorts();

    RouterPorts(const RouterPorts&) = delete;
    RouterPorts& operator=(const RouterPorts&) = delete;

    auto state() const -> State;

private:
    using Mapped = libchiaking::Expected<libchiaking::platform::SocketEndpoint, libchiaking::platform::GatewayError>;

    static constexpr std::uint16_t attempts = 5;
    static constexpr std::uint16_t attemptStep = 10;

    auto open(const libchiaking::platform::StopToken& stop) -> State;
    auto map(std::uint16_t port, const libchiaking::platform::StopToken& stop) -> Mapped;
    void settle(State reached);

    libchiaking::platform::GatewayProvider* gateway;
    std::uint16_t door;
    std::uint16_t guests;
    mutable std::mutex mutex;
    State current = Asking{};
    std::unique_ptr<libchiaking::platform::GatewaySession> session;
    libchiaking::platform::Thread thread;
};

}
