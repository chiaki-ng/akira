#include "accounts/ui/account_badge.hpp"

#include <arisa/components/hstack.hpp>
#include <arisa/components/shape_view.hpp>
#include <arisa/components/text.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include <utility>

namespace akira::accounts::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace theme = ::arisa::theme;

AccountBadge::AccountBadge(PairingAccount account, const app::Strings& strings)
    : account(std::move(account))
    , strings(&strings)
{
}

auto AccountBadge::body(composition::Context&) const -> composition::Element
{
    const theme::ColourRole tone = account.psn ? theme::ColourRole::green : theme::ColourRole::red;
    return components::HStack(components::HStackOptions{ .alignment = components::VerticalAlignment::center,
                                  .spacing = theme::space::sm },
        components::Text(strings->text(account.psn ? "akira/account/badge_psn" : "akira/account/badge_legacy"))
            .font(theme::Font::caption2.weight(theme::Font::Weight::bold))
            .kerning(0.6F)
            .foreground_style(tone)
            .padding(theme::Insets{ .top = theme::Space{ 2.0F }, .leading = theme::Space{ 6.0F },
                .bottom = theme::Space{ 2.0F }, .trailing = theme::Space{ 6.0F } })
            .overlay(components::ShapeView(theme::Shape::rounded(5.0F))
                    .stroke_border(theme::ColourValue(tone), 1.0F)),
        components::Text(strings->format("akira/account/badge_account_id", account.accountId))
            .font(theme::Font::footnote.monospaced_digit())
            .foreground_style(theme::ColourRole::secondary_label))
        .line_limit(1)
        .accessibility_label(strings->format(account.psn ? "akira/account/badge_psn_spoken" : "akira/account/badge_legacy_spoken",
            account.accountId))
        .id(composition::ElementKey{ "account.badge" });
}

}
