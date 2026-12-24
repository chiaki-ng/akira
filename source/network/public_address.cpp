#include "network/public_address.hpp"

#include <algorithm>
#include <array>
#include <cstdint>

namespace akira::network {

auto PublicAddress::reachable(const libchiaking::platform::IpAddress& address) -> bool
{
    struct Range {
        std::uint32_t first;
        std::uint32_t last;
    };
    static constexpr std::array<Range, 8> kept{ {
        { 0x00000000, 0x00FFFFFF },
        { 0x0A000000, 0x0AFFFFFF },
        { 0x64400000, 0x647FFFFF },
        { 0x7F000000, 0x7FFFFFFF },
        { 0xA9FE0000, 0xA9FEFFFF },
        { 0xAC100000, 0xAC1FFFFF },
        { 0xC0A80000, 0xC0A8FFFF },
        { 0xE0000000, 0xFFFFFFFF },
    } };
    return address.is_ipv4() && std::ranges::none_of(kept, [number = address.ipv4_number()](const Range& range) {
        return number >= range.first && number <= range.last;
    });
}

}
