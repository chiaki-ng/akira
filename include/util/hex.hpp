#pragma once

#include <cstddef>
#include <format>
#include <iterator>
#include <span>
#include <string>

namespace akira::hex {

inline auto encode(std::span<const std::byte> bytes) -> std::string
{
    std::string text;
    text.reserve(bytes.size() * 2);
    for (const std::byte value : bytes)
        std::format_to(std::back_inserter(text), "{:02x}", std::to_integer<unsigned>(value));
    return text;
}

}
