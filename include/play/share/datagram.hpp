#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace akira::play::share {

using Nonce = std::array<std::byte, 16>;

struct Hello {
    Nonce guest{};
};

struct Challenge {
    Nonce guest{};
    Nonce host{};
};

struct Knock {};

struct Carried {
    std::uint16_t to = 0;
    std::uint16_t from = 0;
    std::span<const std::byte> payload;
};

enum class Refusal : std::uint8_t { WrongCode, Full };

struct Refused {
    Nonce guest{};
    Refusal reason = Refusal::WrongCode;
};

struct Sealed {
    std::uint64_t sequence = 0;
    std::span<const std::byte> signedPart;
    std::span<const std::byte> body;
    std::span<const std::byte> tag;
};

class Datagram {
public:
    using Content = std::variant<Hello, Challenge, Refused, Sealed, Knock, Carried>;

    static constexpr std::uint16_t port = 9298;
    static constexpr std::uint16_t firstGuestPort = port + 1;
    static constexpr std::uint16_t mostGuests = 3;
    static constexpr std::uint16_t lastGuestPort = port + mostGuests;
    static constexpr std::size_t largest = 1500;
    static constexpr std::size_t tagSize = 16;

    static auto encode(const Hello& hello) -> std::vector<std::byte>;
    static auto encode(const Challenge& challenge) -> std::vector<std::byte>;
    static auto encode(const Refused& refused) -> std::vector<std::byte>;
    static auto encode(const Knock& knock) -> std::vector<std::byte>;
    static auto encode(const Carried& carried) -> std::vector<std::byte>;
    static auto sealedHeader(std::uint64_t sequence) -> std::vector<std::byte>;
    static auto parse(std::span<const std::byte> data) -> std::optional<Content>;

private:
    enum class Kind : std::uint8_t { Hello, Challenge, Refused, Sealed, Knock, Carried };

    static constexpr std::uint32_t magic = 0x414B4D50;
    static constexpr std::uint8_t version = 4;

    static auto begin(Kind kind) -> std::vector<std::byte>;
    static auto nonceAt(std::span<const std::byte> body, std::size_t offset) -> Nonce;
};

}
