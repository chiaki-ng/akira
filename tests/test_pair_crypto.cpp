#include "test_util.hpp"

#include "consoles/pair_crypto.hpp"

#include <libchiaking/platform/crypto/openssl/provider.hpp>
#include <libchiaking/platform/runtime/random_provider.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace akira;

namespace {

std::vector<uint8_t> hexToBytes(const std::string& hex)
{
    std::vector<uint8_t> out;
    out.reserve(hex.size() / 2);
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return 0;
    };
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2)
        out.push_back(static_cast<uint8_t>((nib(hex[i]) << 4) | nib(hex[i + 1])));
    return out;
}

std::string bytesToHex(std::span<const std::byte> bytes)
{
    static const char* d = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (const std::byte value : bytes) {
        out.push_back(d[std::to_integer<int>(value) >> 4]);
        out.push_back(d[std::to_integer<int>(value) & 0x0f]);
    }
    return out;
}

std::vector<std::byte> sealedOf(const std::vector<uint8_t>& desktopPub, const std::vector<uint8_t>& iv,
                                const std::vector<uint8_t>& ct, const std::vector<uint8_t>& mac)
{
    std::vector<std::byte> s{std::byte{'A'}, std::byte{'K'}, std::byte{'P'}, std::byte{'R'}, std::byte{1}};
    const auto append = [&s](const std::vector<uint8_t>& part) {
        for (const uint8_t value : part)
            s.push_back(std::byte{value});
    };
    append(desktopPub);
    append(iv);
    const auto n = static_cast<uint32_t>(ct.size());
    for (const int shift : {24, 16, 8, 0})
        s.push_back(static_cast<std::byte>(n >> shift));
    append(ct);
    append(mac);
    return s;
}

libchiaking::AccessCode code(const char* text)
{
    return *libchiaking::AccessCode::parse(text);
}

const char* kCode = "4729";
const char* kPayload = "{\"duid\":\"0000000700410080deadbeefdeadbeefdeadbeefdeadbeef\",\"hello\":\"akira\"}";

const char* kDesktopPubHex =
    "d65a93977caa3d1b081852ff57a79e465f1660577304baead505dd3a48589cf350185e895372df6221ea3a137557e473fddb6755f05bd507c3c533fce9c91285";
const char* kCtHex =
    "8a282fbdd682557a80e1c5fe349db4cbaf421ade29717f0157c0803726a50dbc4d67edd12f8b53b285eaeecf0d42386cd6bfae8c847b274541c5cbf94b4be4f7c6d983ed7c417dc5f4f91b";
const char* kMacHex = "ba5f8878332de6941f9796222c83e4c716a12f114604443b3310e097cb7a1310";

libchiaking::platform::openssl::OpenSslCryptoProvider openssl;
libchiaking::platform::SystemSecureRandom entropy;

class FixedP256Key final : public libchiaking::platform::EcdhKeyPair {
public:
    explicit FixedP256Key(std::vector<uint8_t> scalar) : scalar_(std::move(scalar)) {}

    auto public_coordinates(std::span<std::byte> output) const
        -> libchiaking::Expected<void, libchiaking::platform::CryptoError> override
    {
        using namespace libchiaking::platform;
        std::array<std::byte, p256_point_size> point{};
        if (auto made = openssl.p256_base_multiply(std::as_bytes(std::span{scalar_}), point); !made)
            return made;
        std::memcpy(output.data(), point.data() + sec1_uncompressed_point_prefix, output.size());
        return {};
    }

    auto derive_secret(std::span<const std::byte> peer, std::span<std::byte> secret) const
        -> libchiaking::Expected<void, libchiaking::platform::CryptoError> override
    {
        using namespace libchiaking::platform;
        std::array<std::byte, p256_point_size> encoded{};
        encoded[0] = std::byte{sec1_uncompressed_tag};
        std::memcpy(encoded.data() + sec1_uncompressed_point_prefix, peer.data(), peer.size());
        std::array<std::byte, p256_point_size> product{};
        if (auto made = openssl.p256_multiply(std::as_bytes(std::span{scalar_}), encoded, product); !made)
            return made;
        std::memcpy(secret.data(), product.data() + sec1_uncompressed_point_prefix, secret.size());
        return {};
    }

private:
    std::vector<uint8_t> scalar_;
};

}

TEST(pair_crypto_seal_matches_the_go_ciphertext)
{
    FixedP256Key switchKey{std::vector<uint8_t>(32, 0x11)};
    const std::vector<uint8_t> desktopPub = hexToBytes(kDesktopPubHex);
    consoles::KeyExchange::Hello hello;
    std::ranges::transform(desktopPub, hello.switchKey.begin(), [](uint8_t value) { return std::byte{value}; });
    hello.saltNonce.fill(std::byte{0x33});
    consoles::KeyExchange::Iv iv;
    iv.fill(std::byte{0x44});

    consoles::KeyExchange exchange{openssl, entropy};
    const auto sealed = exchange.seal(hello, switchKey, iv, std::as_bytes(std::span(std::string_view(kPayload))), code(kCode));
    REQUIRE(sealed.has_value());
    const auto ct = std::span(*sealed).subspan(consoles::KeyExchange::sealedHeaderSize,
        sealed->size() - consoles::KeyExchange::sealedHeaderSize - consoles::KeyExchange::macSize);
    CHECK_EQ(bytesToHex(ct), std::string(kCtHex));
}

TEST(pair_crypto_open_interops_with_go_sealed)
{
    FixedP256Key switchKey{std::vector<uint8_t>(32, 0x11)};
    const std::vector<std::byte> sealed =
        sealedOf(hexToBytes(kDesktopPubHex), std::vector<uint8_t>(16, 0x44), hexToBytes(kCtHex), hexToBytes(kMacHex));
    consoles::KeyExchange::Hello hello;
    hello.saltNonce.fill(std::byte{0x33});

    consoles::KeyExchange exchange{openssl, entropy};
    const auto opened = exchange.open(hello, switchKey, sealed, code(kCode));
    REQUIRE(opened.has_value());
    CHECK_EQ(std::string(opened->view().begin(), opened->view().end()), std::string(kPayload));

    const auto wrong = exchange.open(hello, switchKey, sealed, code("0000"));
    CHECK(!wrong && wrong.error() == consoles::KeyExchange::OpenFailure::badMac);

    std::vector<std::byte> tampered = sealed;
    tampered[90] ^= std::byte{0x01};
    const auto changed = exchange.open(hello, switchKey, tampered, code(kCode));
    CHECK(!changed && changed.error() == consoles::KeyExchange::OpenFailure::badMac);

    const auto cut = exchange.open(hello, switchKey, std::span(sealed).first(sealed.size() - 1), code(kCode));
    CHECK(!cut && cut.error() == consoles::KeyExchange::OpenFailure::malformed);
}

TEST(pair_crypto_generated_keys_round_trip)
{
    consoles::KeyExchange exchange{openssl, entropy};
    auto switchSide = exchange.offer();
    auto desktopSide = exchange.offer();
    REQUIRE(switchSide.has_value());
    REQUIRE(desktopSide.has_value());

    consoles::KeyExchange::Iv iv;
    CHECK(entropy.fill_bytes(iv).has_value());
    const std::string payload("resume-on-console credentials blob");
    const auto sealed =
        exchange.seal(switchSide->hello, *desktopSide->key, iv, std::as_bytes(std::span(payload)), code("1234"));
    REQUIRE(sealed.has_value());

    const auto opened = exchange.open(switchSide->hello, *switchSide->key, *sealed, code("1234"));
    REQUIRE(opened.has_value());
    CHECK_EQ(std::string(opened->view().begin(), opened->view().end()), payload);

    const auto wrong = exchange.open(switchSide->hello, *switchSide->key, *sealed, code("9999"));
    CHECK(!wrong && wrong.error() == consoles::KeyExchange::OpenFailure::badMac);
}
