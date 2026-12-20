#pragma once

#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>

#include "accounts/pairing_account.hpp"
#include "app/strings.hpp"

namespace akira::accounts::ui {

class AccountBadge final : public ::arisa::composition::Component {
public:
    AccountBadge(PairingAccount account, const app::Strings& strings);

    bool operator==(const AccountBadge& other) const = default;

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

private:
    PairingAccount account;
    const app::Strings* strings;
};

}
