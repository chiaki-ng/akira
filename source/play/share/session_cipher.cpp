#include "play/share/session_cipher.hpp"

#include <algorithm>
#include <functional>
#include <numeric>
#include <string_view>
#include <utility>

#include "util/byte_codec.hpp"

namespace akira::play::share {

namespace platform = libchiaking::platform;

SessionCipher::SessionCipher(Direction outgoing, Direction incoming)
    : outgoing(std::move(outgoing))
    , incoming(std::move(incoming))
{
}

auto SessionCipher::Direction::from(platform::CryptoProvider& crypto, std::span<const std::byte> keys)
    -> std::optional<Direction>
{
    auto stream = crypto.aes128_cipher(keys.first(keySize));
    auto mark = crypto.aes128_cipher(keys.subspan(keySize, keySize));
    if (!stream || !mark)
        return std::nullopt;
    return Direction{ .stream = std::move(stream).value(), .mark = std::move(mark).value() };
}

auto SessionCipher::derive(platform::CryptoProvider& crypto, const JoinKey& key, const Challenge& nonces, Side side)
    -> std::optional<SessionCipher>
{
    static constexpr std::string_view purpose = "akira share stream 4";
    util::ByteWriter salt;
    salt.bytes(nonces.guest);
    salt.bytes(nonces.host);
    libchiaking::SecretArray<4 * keySize> keys;
    if (!crypto.hkdf(platform::HkdfDigest::sha256, salt.view(), key.secret(), std::as_bytes(std::span(purpose)), keys.span()))
        return std::nullopt;
    auto hostToGuest = Direction::from(crypto, keys.span().first<2 * keySize>());
    auto guestToHost = Direction::from(crypto, keys.span().last<2 * keySize>());
    if (!hostToGuest || !guestToHost)
        return std::nullopt;
    if (side == Side::Host)
        return SessionCipher(std::move(*hostToGuest), std::move(*guestToHost));
    return SessionCipher(std::move(*guestToHost), std::move(*hostToGuest));
}

auto SessionCipher::applied(const Cipher& stream, std::uint64_t sequence, std::span<const std::byte> data)
    -> std::optional<libchiaking::SecretBytes>
{
    util::ByteWriter counters;
    for (std::uint64_t block = 0; block * blockSize < data.size(); ++block)
    {
        counters.number(sequence);
        counters.number(block);
    }
    auto mixed = libchiaking::SecretBytes::zeroed(counters.view().size());
    if (!stream->encrypt_blocks(counters.view(), mixed.span()) || !mixed.try_resize(data.size()))
        return std::nullopt;
    std::ranges::transform(mixed.span(), data, mixed.begin(), std::bit_xor{});
    return mixed;
}

auto SessionCipher::tagOf(const Cipher& mark, std::uint64_t sequence, std::span<const std::byte> data)
    -> std::optional<std::array<std::byte, Datagram::tagSize>>
{
    util::ByteWriter iv;
    iv.number(std::uint32_t{ 0 });
    iv.number(sequence);
    std::array<std::byte, Datagram::tagSize> tag;
    if (!mark->gmac(iv.view(), data, tag))
        return std::nullopt;
    return tag;
}

auto SessionCipher::same(std::span<const std::byte> left, std::span<const std::byte> right) -> bool
{
    return left.size() == right.size()
        && std::transform_reduce(left.begin(), left.end(), right.begin(), std::byte{ 0 }, std::bit_or{}, std::bit_xor{})
        == std::byte{ 0 };
}

auto SessionCipher::seal(std::span<const std::byte> plain) -> std::optional<std::vector<std::byte>>
{
    const std::uint64_t sequence = nextSequence++;
    const auto body = applied(outgoing.stream, sequence, plain);
    if (!body)
        return std::nullopt;
    std::vector<std::byte> made = Datagram::sealedHeader(sequence);
    made.insert(made.end(), body->begin(), body->end());
    const auto tag = tagOf(outgoing.mark, sequence, made);
    if (!tag)
        return std::nullopt;
    made.insert(made.end(), tag->begin(), tag->end());
    return made;
}

auto SessionCipher::open(const Sealed& sealed) -> std::optional<libchiaking::SecretBytes>
{
    if (!fresh(sealed.sequence))
        return std::nullopt;
    const auto tag = tagOf(incoming.mark, sealed.sequence, sealed.signedPart);
    if (!tag || !same(*tag, sealed.tag))
        return std::nullopt;
    auto plain = applied(incoming.stream, sealed.sequence, sealed.body);
    if (plain)
        remember(sealed.sequence);
    return plain;
}

auto SessionCipher::fresh(std::uint64_t sequence) const -> bool
{
    if (sequence > newest)
        return true;
    const std::uint64_t age = newest - sequence;
    return sequence != 0 && age < windowSize && ((seen >> age) & 1U) == 0;
}

void SessionCipher::remember(std::uint64_t sequence)
{
    if (sequence > newest)
    {
        const std::uint64_t moved = sequence - newest;
        seen = moved >= windowSize ? 0 : seen << moved;
        newest = sequence;
    }
    seen |= std::uint64_t{ 1 } << (newest - sequence);
}

}
