#include "play/share/datagram.hpp"

#include <algorithm>

#include "util/byte_codec.hpp"

namespace akira::play::share {

auto Datagram::begin(Kind kind) -> std::vector<std::byte>
{
    util::ByteWriter to;
    to.number(magic);
    to.number(version);
    to.number(static_cast<std::uint8_t>(kind));
    return to.take();
}

auto Datagram::encode(const Hello& hello) -> std::vector<std::byte>
{
    std::vector<std::byte> made = begin(Kind::Hello);
    made.insert(made.end(), hello.guest.begin(), hello.guest.end());
    made.resize(made.size() + sizeof(Nonce));
    return made;
}

auto Datagram::encode(const Challenge& challenge) -> std::vector<std::byte>
{
    std::vector<std::byte> made = begin(Kind::Challenge);
    made.insert(made.end(), challenge.guest.begin(), challenge.guest.end());
    made.insert(made.end(), challenge.host.begin(), challenge.host.end());
    return made;
}

auto Datagram::encode(const Refused& refused) -> std::vector<std::byte>
{
    std::vector<std::byte> made = begin(Kind::Refused);
    made.insert(made.end(), refused.guest.begin(), refused.guest.end());
    made.push_back(static_cast<std::byte>(refused.reason));
    return made;
}

auto Datagram::encode(const Knock&) -> std::vector<std::byte>
{
    return begin(Kind::Knock);
}

auto Datagram::encode(const Carried& carried) -> std::vector<std::byte>
{
    util::ByteWriter to;
    to.bytes(begin(Kind::Carried));
    to.number(carried.to);
    to.number(carried.from);
    to.bytes(carried.payload);
    return to.take();
}

auto Datagram::sealedHeader(std::uint64_t sequence) -> std::vector<std::byte>
{
    util::ByteWriter to;
    to.bytes(begin(Kind::Sealed));
    to.number(sequence);
    return to.take();
}

auto Datagram::nonceAt(std::span<const std::byte> body, std::size_t offset) -> Nonce
{
    Nonce nonce;
    std::ranges::copy(body.subspan(offset, nonce.size()), nonce.begin());
    return nonce;
}

auto Datagram::parse(std::span<const std::byte> data) -> std::optional<Content>
{
    util::ByteReader from(data);
    if (from.number<std::uint32_t>() != magic || from.number<std::uint8_t>() != version)
        return std::nullopt;
    const std::optional<std::uint8_t> kind = from.number<std::uint8_t>();
    if (!kind)
        return std::nullopt;
    if (*kind == static_cast<std::uint8_t>(Kind::Sealed))
    {
        const std::optional<std::uint64_t> sequence = from.number<std::uint64_t>();
        const std::span<const std::byte> body = from.rest();
        if (!sequence || body.size() <= tagSize)
            return std::nullopt;
        return Content(Sealed{ .sequence = *sequence,
            .signedPart = data.first(data.size() - tagSize),
            .body = body.first(body.size() - tagSize),
            .tag = body.last(tagSize) });
    }
    if (*kind == static_cast<std::uint8_t>(Kind::Carried))
    {
        const std::optional<std::uint16_t> to = from.number<std::uint16_t>();
        const std::optional<std::uint16_t> source = from.number<std::uint16_t>();
        if (!to || !source || from.empty())
            return std::nullopt;
        return Content(Carried{ .to = *to, .from = *source, .payload = from.rest() });
    }
    const std::span<const std::byte> body = from.rest();
    if (*kind == static_cast<std::uint8_t>(Kind::Hello) && body.size() == 2 * sizeof(Nonce))
        return Content(Hello{ nonceAt(body, 0) });
    if (*kind == static_cast<std::uint8_t>(Kind::Challenge) && body.size() == 2 * sizeof(Nonce))
        return Content(Challenge{ .guest = nonceAt(body, 0), .host = nonceAt(body, sizeof(Nonce)) });
    if (*kind == static_cast<std::uint8_t>(Kind::Refused) && body.size() == sizeof(Nonce) + 1
        && body.back() <= static_cast<std::byte>(Refusal::Full))
        return Content(Refused{ .guest = nonceAt(body, 0), .reason = static_cast<Refusal>(body.back()) });
    if (*kind == static_cast<std::uint8_t>(Kind::Knock) && body.empty())
        return Content(Knock{});
    return std::nullopt;
}

}
