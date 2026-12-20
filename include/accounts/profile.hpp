#ifndef AKIRA_PROFILE_HPP
#define AKIRA_PROFILE_HPP

#include <cstdint>
#include <optional>
#include <string>

#include <libchiaking/users_types.hpp>

#include "util/base64.hpp"
#include "util/hex.hpp"

namespace akira::accounts {

struct Profile {
    int64_t id = 0;

    std::string onlineId;
    std::optional<libchiaking::AccountId> account;

    std::string avatarUrl;
    bool isPlus = false;
    std::string region;
    int trophyLevel = 0;
    bool trophiesEnabled = true;

    bool legacy = false;

    bool isRemote() const { return !legacy && account.has_value(); }
    bool isLegacy() const { return legacy; }
    bool hasIdentity() const { return account.has_value() || !onlineId.empty(); }

    std::string accountText() const {
        return account ? akira::base64::encode(account->bytes()) : std::string();
    }

    std::string accountHex() const {
        return account ? akira::hex::encode(account->bytes()) : std::string();
    }

    std::string label() const {
        if (!onlineId.empty()) return onlineId;
        return accountText();
    }
};

}

#endif // AKIRA_PROFILE_HPP
