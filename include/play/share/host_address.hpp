#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <libchiaking/platform/platform.hpp>

namespace akira::play::share {

class HostAddress {
public:
    static auto parse(std::string_view typed) -> std::optional<libchiaking::platform::SocketEndpoint>;
    static auto parseWithPort(std::string_view typed) -> std::optional<libchiaking::platform::SocketEndpoint>;
    static auto port(std::string_view digits) -> std::optional<std::uint16_t>;
    static auto joined(std::string_view address, std::string_view port) -> std::string;
    static auto shown(const libchiaking::platform::SocketEndpoint& host) -> std::string;
    static auto withPort(const libchiaking::platform::SocketEndpoint& address) -> std::string;

private:
    static constexpr std::string_view portMarks = ":-";
};

}
