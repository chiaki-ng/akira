#pragma once

#include <optional>
#include <string>

#include <libchiaking/users_types.hpp>

namespace akira::consoles {

class PsnIdentity {
public:
    enum class Missing { AccountId, OnlineId };

    PsnIdentity(std::optional<libchiaking::AccountId> account, std::string onlineId);

    std::optional<Missing> missingFor(bool needsAccountId) const;

private:
    std::optional<libchiaking::AccountId> account;
    std::string onlineId;
};

}
