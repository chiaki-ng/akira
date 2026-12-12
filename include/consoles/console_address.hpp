#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace akira::consoles {

class ConsoleAddress {
public:
    static std::optional<ConsoleAddress> parse(std::string text);

    const std::string& text() const { return value; }

    friend bool operator==(const ConsoleAddress&, const ConsoleAddress&) = default;

private:
    explicit ConsoleAddress(std::string text);

    static constexpr std::size_t hostnameLimit = 253;
    static constexpr std::size_t labelLimit = 63;

    static std::vector<std::string_view> labelsOf(std::string_view text);
    static bool isIpv4(std::string_view text);
    static bool isOctet(std::string_view digits);
    static bool isHostname(std::string_view text);
    static bool isLabel(std::string_view label);

    std::string value;
};

}
