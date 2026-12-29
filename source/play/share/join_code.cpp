#include "play/share/join_code.hpp"

#include <algorithm>
#include <cctype>

namespace akira::play::share {

auto JoinCode::generate(libchiaking::platform::SecureRandomProvider& random) -> std::optional<JoinCode>
{
    libchiaking::SecretArray<length> drawn;
    if (!random.fill_bytes(drawn.span()))
        return std::nullopt;
    Symbols symbols;
    std::ranges::transform(drawn, symbols.begin(),
        [](std::byte value) { return alphabet[std::to_integer<std::size_t>(value) % alphabet.size()]; });
    return JoinCode(std::move(symbols));
}

auto JoinCode::parse(std::string_view typed) -> std::optional<JoinCode>
{
    Symbols symbols;
    std::size_t used = 0;
    for (const char each : typed)
    {
        if (each == '-' || each == ' ')
            continue;
        const char symbol = static_cast<char>(std::toupper(static_cast<unsigned char>(each)));
        if (used == length || !alphabet.contains(symbol))
            return std::nullopt;
        symbols[used++] = symbol;
    }
    if (used != length)
        return std::nullopt;
    return JoinCode(std::move(symbols));
}

auto JoinCode::shown() const -> std::string
{
    const std::string_view text(symbols.data(), length);
    return std::string(text.substr(0, length / 2)) + "-" + std::string(text.substr(length / 2));
}

}
