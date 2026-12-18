#ifndef AKIRA_PAIR_CRYPTO_HPP
#define AKIRA_PAIR_CRYPTO_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <libchiaking/platform/platform.hpp>
#include <libchiaking/play_types.hpp>
#include <libchiaking/users_types.hpp>

namespace akira::consoles {

class KeyExchange {
public:
    static constexpr std::size_t publicKeySize = 64;
    static constexpr std::size_t saltNonceSize = 16;
    static constexpr std::size_t ivSize = 16;
    static constexpr std::size_t macSize = libchiaking::platform::hmac_sha256_digest_size;
    static constexpr std::size_t sealedHeaderSize = 5 + publicKeySize + ivSize + 4;
    static constexpr std::size_t largestCiphertext = 65536;

    using PublicKey = std::array<std::byte, publicKeySize>;
    using SaltNonce = std::array<std::byte, saltNonceSize>;
    using Iv = std::array<std::byte, ivSize>;

    struct Hello {
        PublicKey switchKey{};
        SaltNonce saltNonce{};

        auto encode() const -> std::vector<std::byte>;
    };

    struct Offer {
        Hello hello;
        std::unique_ptr<libchiaking::platform::EcdhKeyPair> key;
    };

    enum class OpenFailure { malformed, badKey, badMac };

    KeyExchange(libchiaking::platform::CryptoProvider& crypto, libchiaking::platform::SecureRandomProvider& random) noexcept;

    auto offer() -> std::optional<Offer>;
    [[nodiscard]] auto open(const Hello& hello, const libchiaking::platform::EcdhKeyPair& switchKey,
        std::span<const std::byte> sealed, const libchiaking::AccessCode& code) const
        -> libchiaking::Expected<libchiaking::SecretBytes, OpenFailure>;
    auto seal(const Hello& hello, const libchiaking::platform::EcdhKeyPair& desktopKey, const Iv& iv,
        std::span<const std::byte> payload, const libchiaking::AccessCode& code) const -> std::optional<std::vector<std::byte>>;
    static auto ciphertextSize(std::span<const std::byte, sealedHeaderSize> header) noexcept -> std::size_t;

private:
    static constexpr std::size_t keySize = 32;
    static constexpr std::size_t blockSize = 16;
    static constexpr std::size_t scheduleSize = 240;
    static constexpr std::array<std::byte, 4> magic{ std::byte{ 'A' }, std::byte{ 'K' }, std::byte{ 'P' }, std::byte{ 'R' } };
    static constexpr std::byte version{ 1 };
    static constexpr std::string_view info = "akira-pair-v1";

    using Key = libchiaking::SecretArray<keySize>;
    using Mac = std::array<std::byte, macSize>;

    struct Keys {
        Key encryption;
        Key authentication;
    };

    static auto publicKeyOf(const libchiaking::platform::EcdhKeyPair& key) -> std::optional<PublicKey>;
    auto keys(const libchiaking::platform::EcdhKeyPair& own, std::span<const std::byte, publicKeySize> peer,
        const SaltNonce& saltNonce, const libchiaking::AccessCode& code) const -> std::optional<Keys>;
    auto mac(const Key& key, std::span<const std::byte> data) const -> std::optional<Mac>;
    static auto sameMac(std::span<const std::byte, macSize> left, std::span<const std::byte, macSize> right) noexcept -> bool;
    static void encryptCtr(const Key& key, const Iv& iv, std::span<std::byte> data);
    static void expandKey(const Key& key, std::span<std::uint8_t, scheduleSize> schedule);
    static void encryptBlock(std::span<const std::uint8_t, scheduleSize> schedule, std::span<std::uint8_t, blockSize> block);
    static auto doubled(std::uint8_t value) -> std::uint8_t;
    static auto substituted(std::uint8_t value) -> std::uint8_t;

    libchiaking::platform::CryptoProvider& crypto;
    libchiaking::platform::SecureRandomProvider& random;
};

}

#endif
