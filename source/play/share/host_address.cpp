#include "play/share/host_address.hpp"

#include <charconv>

#include "play/share/datagram.hpp"
#include "util/text_format.hpp"

namespace akira::play::share {

namespace platform = libchiaking::platform;

auto HostAddress::parse(std::string_view typed) -> std::optional<platform::SocketEndpoint>
{
    const auto first = typed.find_first_not_of(' ');
    if (first == std::string_view::npos)
        return std::nullopt;
    typed = typed.substr(first, typed.find_last_not_of(' ') - first + 1);
    const auto colon = typed.find_first_of(portMarks);
    const auto address = platform::parse_ip_address(typed.substr(0, colon));
    if (!address || !address->is_ipv4() || address->is_unspecified())
        return std::nullopt;
    if (colon == std::string_view::npos)
        return platform::SocketEndpoint{ .address = *address, .port = Datagram::port };
    const std::optional<std::uint16_t> typedPort = port(typed.substr(colon + 1));
    if (!typedPort)
        return std::nullopt;
    return platform::SocketEndpoint{ .address = *address, .port = *typedPort };
}

auto HostAddress::parseWithPort(std::string_view typed) -> std::optional<platform::SocketEndpoint>
{
    return typed.find_first_of(portMarks) == std::string_view::npos ? std::nullopt : parse(typed);
}

auto HostAddress::port(std::string_view digits) -> std::optional<std::uint16_t>
{
    std::uint16_t read = 0;
    const char* last = digits.data() + digits.size();
    const auto [end, error] = std::from_chars(digits.data(), last, read);
    if (error != std::errc{} || end != last || read == 0)
        return std::nullopt;
    return read;
}

auto HostAddress::joined(std::string_view address, std::string_view port) -> std::string
{
    return port.empty() ? std::string(address) : text::format("{}:{}", address, port);
}

auto HostAddress::shown(const platform::SocketEndpoint& host) -> std::string
{
    return host.port == Datagram::port ? platform::to_string(host.address) : withPort(host);
}

auto HostAddress::withPort(const platform::SocketEndpoint& address) -> std::string
{
    return text::format("{}:{}", platform::to_string(address.address), address.port);
}

}
