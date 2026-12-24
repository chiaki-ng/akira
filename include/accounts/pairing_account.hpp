#pragma once

#include <string>

namespace akira::accounts {

struct PairingAccount {
    std::string accountId;
    bool psn = false;

    friend bool operator==(const PairingAccount&, const PairingAccount&) = default;
};

}
