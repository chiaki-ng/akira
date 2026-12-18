#pragma once

#include <string_view>

namespace akira::text {

inline auto trimmed(std::string_view text) -> std::string_view
{
    constexpr std::string_view blanks = " \t\r\n";
    const std::size_t first = text.find_first_not_of(blanks);
    if (first == std::string_view::npos)
        return {};
    return text.substr(first, text.find_last_not_of(blanks) - first + 1);
}

}
