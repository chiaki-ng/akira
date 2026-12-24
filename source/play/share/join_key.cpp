#include "play/share/join_key.hpp"

namespace akira::play::share {

auto JoinKey::stretch(libchiaking::platform::CryptoProvider& crypto, const JoinCode& code, const Nonce& host)
    -> std::optional<JoinKey>
{
    Key made;
    if (!crypto.scrypt(code.secret(), host, cost, made.span()))
        return std::nullopt;
    return JoinKey(std::move(made));
}

}
