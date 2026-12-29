#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include <libchiaking/platform/platform.hpp>
#include <libchiaking/play_types.hpp>

#include "play/share/datagram.hpp"
#include "play/share/join_key.hpp"

namespace akira::play::share {

class SessionCipher {
public:
    enum class Side { Host, Guest };

    static auto derive(libchiaking::platform::CryptoProvider& crypto, const JoinKey& key, const Challenge& nonces,
        Side side) -> std::optional<SessionCipher>;

    [[nodiscard]] auto seal(std::span<const std::byte> plain) -> std::optional<std::vector<std::byte>>;
    [[nodiscard]] auto open(const Sealed& sealed) -> std::optional<libchiaking::SecretBytes>;

private:
    using Cipher = std::unique_ptr<libchiaking::platform::Aes128Cipher>;

    static constexpr std::size_t keySize = libchiaking::platform::aes128_key_size;
    static constexpr std::size_t blockSize = libchiaking::platform::aes128_block_size;
    static constexpr std::uint64_t windowSize = 64;

    struct Direction {
        Cipher stream;
        Cipher mark;

        static auto from(libchiaking::platform::CryptoProvider& crypto, std::span<const std::byte> keys)
            -> std::optional<Direction>;
    };

    SessionCipher(Direction outgoing, Direction incoming);

    static auto applied(const Cipher& stream, std::uint64_t sequence, std::span<const std::byte> data)
        -> std::optional<libchiaking::SecretBytes>;
    static auto tagOf(const Cipher& mark, std::uint64_t sequence, std::span<const std::byte> data)
        -> std::optional<std::array<std::byte, Datagram::tagSize>>;
    static auto same(std::span<const std::byte> left, std::span<const std::byte> right) -> bool;
    auto fresh(std::uint64_t sequence) const -> bool;
    void remember(std::uint64_t sequence);

    Direction outgoing;
    Direction incoming;
    std::uint64_t nextSequence = 1;
    std::uint64_t newest = 0;
    std::uint64_t seen = 0;
};

}
