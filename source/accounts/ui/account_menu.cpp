#include "accounts/ui/account_menu.hpp"

#include <arisa/components/button.hpp>
#include <arisa/components/environment.hpp>
#include <arisa/components/button_border_shape.hpp>
#include <arisa/components/button_style.hpp>
#include <arisa/components/divider.hpp>
#include <arisa/components/group.hpp>
#include <arisa/components/hstack.hpp>
#include <arisa/components/image.hpp>
#include <arisa/components/text.hpp>
#include <arisa/controls/menu.hpp>
#include <arisa/controls/menu_style.hpp>
#include <arisa/theme/colour.hpp>
#include <arisa/theme/glass.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include <format>
#include <string>
#include <utility>
#include <vector>

#include "accounts/ui/account_avatar.hpp"
#include "util/text_format.hpp"

namespace akira::accounts::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;
namespace theme = ::arisa::theme;

AccountMenu::AccountMenu(AccountModel& model, const app::Strings& strings)
    : model(&model)
    , strings(&strings)
{
}

auto AccountMenu::choices(AccountModel& model, const AccountModel::View& view, const app::Strings& strings)
    -> std::function<composition::Element()>
{
    AccountModel* held = &model;
    std::vector<AccountDesk::Entry> entries = view.entries;
    const std::string unnamed = strings.text("akira/settings/unnamed_profile");
    const std::string add = strings.text("akira/settings/add_profile");
    const std::string legacy = strings.text("akira/settings/profile_legacy");
    return [held, entries = std::move(entries), unnamed, add, legacy] {
        std::vector<composition::Element> items;
        for (const AccountDesk::Entry& entry : entries)
        {
            const std::string name = entry.name.empty() ? unnamed : entry.name;
            const std::string label = entry.kind == AccountDesk::Kind::Legacy
                ? akira::text::format("{} · {}", name, legacy)
                : name;
            auto chosen = [held, id = entry.id] { held->switchTo(id); };
            composition::Element item = entry.active
                ? composition::Element(components::Button(label, components::Image::SystemName{ "check" }, chosen))
                : composition::Element(components::Button(label, chosen));
            items.push_back(std::move(item).id(composition::ElementKey{ akira::text::format("header.profile.{}", entry.id) }));
        }
        items.push_back(components::Divider());
        items.push_back(components::Button(add, components::Image::SystemName{ "person_add" }, [held] { held->welcome(true); }));
        return composition::Element(components::Group(std::move(items)));
    };
}

auto AccountMenu::body(composition::Context& context) const -> composition::Element
{
    const AccountModel::View& view = context.read(model->view());
    const AccountDesk::Summary shown = view.summary.value_or(AccountDesk::Summary{});
    const std::string name = shown.name.empty() ? strings->text("akira/settings/no_active_profile") : shown.name;
    std::vector<composition::Element> label;
    label.push_back(AccountAvatar(shown.name, shown.avatarUrl, avatarSide));
    label.push_back(components::Text(name).font(theme::Font::callout).font_weight(theme::Font::Weight::medium).line_limit(1)
            .frame({ .max_width = nameWidth, .alignment = composition::Alignment::leading }));
    if (shown.kind == AccountDesk::Kind::Legacy)
        label.push_back(legacyBadge(*strings));
    return controls::Menu(choices(*model, view, *strings),
        components::HStack(components::HStackOptions{ .spacing = theme::Space{ 10.0F } }, std::move(label)))
        .menu_style(controls::MenuStyle::button())
        .button_style(components::ButtonStyle::glass(theme::Glass::clear()))
        .button_border_shape(components::ButtonBorderShape::capsule())
        .id(composition::ElementKey{ "header.account" });
}

auto AccountMenu::legacyBadge(const app::Strings& strings) -> composition::Element
{
    return components::Text(strings.text("akira/settings/profile_legacy"))
        .font(theme::Font::caption.weight(theme::Font::Weight::semibold))
        .foreground_style(theme::ColourRole::orange)
        .line_limit(1)
        .padding(theme::Insets::symmetric(theme::Space{ 8.0F }, theme::Space{ 3.0F }))
        .background(theme::ColourValue(theme::ColourRole::orange).opacity(0.16F), theme::Shape::capsule())
        .id(composition::ElementKey{ "header.account.legacy" });
}

}
