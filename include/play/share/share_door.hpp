#pragma once

#include <string>

#include "play/share/invitation.hpp"

namespace akira::play::share {

class ShareDoor {
public:
    virtual ~ShareDoor() = default;

    virtual auto lastHost() const -> std::string = 0;
    virtual void join(Invitation invitation) = 0;
};

}
