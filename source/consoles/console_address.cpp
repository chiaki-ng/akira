#include "consoles/console_address.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <ranges>
#include <system_error>
#include <utility>
#include <vector>

namespace akira::consoles {

ConsoleAddress::ConsoleAddress(std::string text)
    : value(std::move(text))
{
}

std::optional<ConsoleAddress> ConsoleAddress::parse(std::string text)
{
    if (!isIpv4(text) && !isHostname(text))
        return std::nullopt;
    return ConsoleAddress(std::move(text));
}

std::vector<std::string_view> ConsoleAddress::labelsOf(std::string_view text)
{
    std::vector<std::string_view> labels;
    for (const auto label : std::views::split(text, '.'))
        labels.emplace_back(label.begin(), label.end());
    return labels;
}

bool ConsoleAddress::isIpv4(std::string_view text)
{
    const auto octets = labelsOf(text);
    return octets.size() == 4 && std::ranges::all_of(octets, isOctet);
}

bool ConsoleAddress::isOctet(std::string_view digits)
{
    if (digits.empty() || digits.size() > 3 || (digits.size() > 1 && digits.front() == '0'))
        return false;
    unsigned int value = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
    return error == std::errc{} && end == digits.data() + digits.size() && value <= 255;
}

bool ConsoleAddress::isHostname(std::string_view text)
{
    if (text.empty() || text.size() > hostnameLimit)
        return false;
    const auto labels = labelsOf(text);
    if (labels.size() < 2 || !std::ranges::all_of(labels, isLabel))
        return false;
    // TLDs must contain at least one letter - reject pure numeric strings like "192.168.50.266"
    return std::ranges::any_of(labels.back(), [](unsigned char c) { return std::isalpha(c) != 0; });
}

bool ConsoleAddress::isLabel(std::string_view label)
{
    if (label.empty() || label.size() > labelLimit || label.front() == '-' || label.back() == '-')
        return false;
    return std::ranges::all_of(label, [](unsigned char c) { return std::isalnum(c) != 0 || c == '-'; });
}

}
