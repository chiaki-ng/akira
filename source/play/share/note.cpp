#include "play/share/note.hpp"

#include <algorithm>

namespace akira::play::share {

auto Note::farewell() -> Note
{
    Note last;
    last.leaving = true;
    return last;
}

auto Note::decode(std::span<const std::byte> data) -> std::optional<Note>
{
    if (data.empty())
        return std::nullopt;
    if (data.front() == farewellMark)
        return data.size() == 1 ? std::optional(farewell()) : std::nullopt;
    const auto digitCount = std::to_integer<std::size_t>(data.front());
    data = data.subspan(1);
    if (digitCount > data.size())
        return std::nullopt;
    const auto characters = [](std::span<const std::byte> bytes) {
        return std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    };
    Note read;
    if (!read.writeCode(characters(data.first(digitCount))) || !read.write(characters(data.subspan(digitCount))))
        return std::nullopt;
    return read;
}

auto Note::encode() const -> libchiaking::SecretBytes
{
    if (leaving)
    {
        auto mark = libchiaking::SecretBytes::zeroed(1);
        mark[0] = farewellMark;
        return mark;
    }
    auto made = libchiaking::SecretBytes::zeroed(1 + digits.size() + exchange.size());
    made[0] = static_cast<std::byte>(digits.size());
    const auto after = std::ranges::copy(digits.bytes(), made.begin() + 1).out;
    std::ranges::copy(exchange.bytes(), after);
    return made;
}

auto Note::clone() const -> Note
{
    Note copy;
    copy.exchange = exchange.clone();
    copy.digits = digits.clone();
    copy.leaving = leaving;
    return copy;
}

auto Note::write(std::string_view text) -> bool
{
    if (text.size() > longestText)
        return false;
    exchange = libchiaking::SecretString(text);
    return true;
}

auto Note::writeCode(std::string_view code) -> bool
{
    if (!code.empty() && code.size() != codeSize)
        return false;
    digits = libchiaking::SecretString(code);
    return true;
}

}
