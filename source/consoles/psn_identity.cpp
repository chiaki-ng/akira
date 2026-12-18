#include "consoles/psn_identity.hpp"

#include <utility>

namespace akira::consoles {

PsnIdentity::PsnIdentity(std::optional<libchiaking::AccountId> account, std::string onlineId)
    : account(account)
    , onlineId(std::move(onlineId))
{
}

std::optional<PsnIdentity::Missing> PsnIdentity::missingFor(bool needsAccountId) const
{
    if (needsAccountId && !account)
        return Missing::AccountId;
    if (!needsAccountId && onlineId.empty())
        return Missing::OnlineId;
    return std::nullopt;
}

}
