#pragma once

#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace akira::util {

class ByteWriter {
public:
    template <std::integral Value>
    void number(Value value)
    {
        const auto bits = static_cast<std::make_unsigned_t<Value>>(value);
        for (std::size_t index = sizeof(Value); index-- > 0;)
            written.push_back(static_cast<std::byte>((bits >> (index * 8)) & 0xffU));
    }

    void real(float value) { number(std::bit_cast<std::uint32_t>(value)); }
    void bytes(std::span<const std::byte> data) { written.insert(written.end(), data.begin(), data.end()); }
    auto view() const -> std::span<const std::byte> { return written; }
    auto take() -> std::vector<std::byte> { return std::exchange(written, {}); }

private:
    std::vector<std::byte> written;
};

class ByteReader {
public:
    explicit ByteReader(std::span<const std::byte> data)
        : left(data)
    {
    }

    template <std::integral Value>
    [[nodiscard]] auto number() -> std::optional<Value>
    {
        if (left.size() < sizeof(Value))
            return std::nullopt;
        std::uint64_t bits = 0;
        for (const std::byte each : left.first(sizeof(Value)))
            bits = (bits << 8) | std::to_integer<std::uint64_t>(each);
        left = left.subspan(sizeof(Value));
        return static_cast<Value>(static_cast<std::make_unsigned_t<Value>>(bits));
    }

    [[nodiscard]] auto real() -> std::optional<float>
    {
        const std::optional<std::uint32_t> bits = number<std::uint32_t>();
        return bits ? std::optional(std::bit_cast<float>(*bits)) : std::nullopt;
    }

    [[nodiscard]] auto rest() -> std::span<const std::byte> { return std::exchange(left, {}); }
    auto empty() const -> bool { return left.empty(); }

private:
    std::span<const std::byte> left;
};

}
