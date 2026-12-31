#include "settings/ui/settings_screen.hpp"

#include <arisa/components/button.hpp>
#include <arisa/components/button_border_shape.hpp>
#include <arisa/components/button_role.hpp>
#include <arisa/components/button_style.hpp>
#include <arisa/components/environment.hpp>
#include <arisa/components/divider.hpp>
#include <arisa/components/group.hpp>
#include <arisa/components/hstack.hpp>
#include <arisa/components/image.hpp>
#include <arisa/components/scroll_view.hpp>
#include <arisa/components/spacer.hpp>
#include <arisa/components/text.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/composition/geometry_proxy.hpp>
#include <arisa/composition/binding.hpp>
#include <arisa/composition/content_shape_kinds.hpp>
#include <arisa/composition/default_focus_evaluation_priority.hpp>
#include <arisa/composition/namespace.hpp>
#include <arisa/composition/visibility.hpp>
#include <arisa/controls/toggle_style.hpp>
#include <arisa/presentation/alert.hpp>
#include <arisa/presentation/presentations.hpp>
#include <arisa/provider/input/buttons.hpp>
#include <arisa/structure/form.hpp>
#include <arisa/structure/form_style.hpp>
#include <arisa/theme/colour.hpp>
#include <arisa/theme/glass.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include <algorithm>
#include <type_traits>
#include <cstddef>
#include <utility>

#include "accounts/ui/account_section.hpp"
#include "app/arisa/about_page.hpp"
#include "app/arisa/build_info_page.hpp"
#include "app/version.hpp"
#include "log/ui/log_browser.hpp"
#include "network/ui/nat_section.hpp"
#include "network/ui/holepunch_section.hpp"
#include "network/ui/network_section.hpp"
#include "network/ui/tunnel_section.hpp"
#include "play/ui/button_board_view.hpp"
#include "settings/developer_settings.hpp"
#include "settings/ui/config_page.hpp"
#include "settings/ui/benchmark_page.hpp"
#include "settings/ui/controls_section.hpp"
#include "settings/ui/debug_section.hpp"
#include "settings/ui/developer_section.hpp"
#include "settings/ui/discovery_log_page.hpp"
#include "settings/ui/entry_sheet.hpp"
#include "settings/ui/update_sheet.hpp"
#include "settings/ui/general_section.hpp"
#include "settings/ui/pad_page.hpp"
#include "settings/ui/picture_section.hpp"
#include "settings/ui/power_user_section.hpp"
#include "settings/ui/updates_section.hpp"

namespace akira::settings::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;
namespace provider = ::arisa::provider;
namespace structure = ::arisa::structure;
namespace theme = ::arisa::theme;

SettingsScreen::SettingsScreen(Parts parts, const app::Strings& strings, app::arisa::ShellModel& shell,
    composition::Namespace::ID home)
    : parts(parts)
    , strings(&strings)
    , shell(&shell)
    , home(home)
{
}

auto SettingsScreen::pages(const SettingsModel& model) -> std::vector<Page>
{
    std::vector<Page> shown{ Page::About };
    if (model.features().accounts)
        shown.push_back(Page::Account);
    shown.insert(shown.end(), { Page::General, Page::Picture, Page::Controls });
    if (model.features().selfUpdate)
        shown.push_back(Page::Updates);
    shown.push_back(Page::Network);
    shown.push_back(Page::Debug);
    shown.push_back(Page::Config);
    shown.push_back(Page::BuildInfo);
    if (model.parts().developer.powerUserMenuUnlocked())
    {
        shown.push_back(Page::PowerUser);
        shown.push_back(Page::Developer);
    }
    return shown;
}

auto SettingsScreen::next(const std::vector<Page>& shown, Page current, int step) -> Page
{
    const auto found = std::ranges::find(shown, current);
    const int count = static_cast<int>(shown.size());
    const int at = found == shown.end() ? 0 : static_cast<int>(found - shown.begin());
    return shown[static_cast<std::size_t>(((at + step) % count + count) % count)];
}

void SettingsScreen::turn(const composition::StateHandle<Page>& chosen, const composition::FocusBinding<std::size_t>& focus,
    SettingsModel& model, const std::vector<Page>& shown, Page current, int step)
{
    const Page target = next(shown, current, step);
    model.close();
    chosen.set(target);
    if (focus.get())
        focus.set(static_cast<std::size_t>(std::ranges::find(shown, target) - shown.begin()));
}

auto SettingsScreen::title(Page shown) const -> std::string
{
    switch (shown)
    {
        case Page::Account: return strings->text("akira/settings/menu_account");
        case Page::BuildInfo: return strings->text("akira/settings/menu_build_info");
        case Page::About: return strings->text("akira/settings/menu_about");
        case Page::General: return strings->text("akira/settings/menu_general");
        case Page::Picture: return strings->text("akira/settings/menu_picture");
        case Page::Controls: return strings->text("akira/settings/menu_controls");
        case Page::Updates: return strings->text("akira/settings/menu_updates");
        case Page::Network: return strings->text("akira/settings/menu_network");
        case Page::Debug: return strings->text("akira/settings/menu_debug");
        case Page::Config: return strings->text("akira/settings/menu_config");
        case Page::PowerUser: return strings->text("akira/settings/menu_power_user");
        case Page::Developer: return strings->text("akira/settings/menu_developer");
    }
    return {};
}

auto SettingsScreen::symbol(Page shown) -> std::string
{
    switch (shown)
    {
        case Page::Account: return "account_circle";
        case Page::BuildInfo: return "memory";
        case Page::About: return "info";
        case Page::General: return "settings";
        case Page::Picture: return "tv";
        case Page::Controls: return "sports_esports";
        case Page::Updates: return "update";
        case Page::Network: return "wifi";
        case Page::Debug: return "report";
        case Page::Config: return "description";
        case Page::PowerUser: return "bolt";
        case Page::Developer: return "science";
    }
    return "circle";
}

auto SettingsScreen::developerTool(Page shown) -> bool
{
    return shown == Page::PowerUser || shown == Page::Developer;
}

auto SettingsScreen::content(Page shown) const -> composition::Element
{
    SettingsModel& model = *parts.model;
    const HelpCatalog& help = *parts.help;
    switch (shown)
    {
        case Page::Account:
            if (parts.accounts)
                return accounts::ui::AccountSection(*parts.accounts, help, *strings);
            break;
        case Page::BuildInfo: return app::arisa::BuildInfoPage(model.features().buildInfoFile, *strings);
        case Page::About:
        {
            static const std::vector<std::string> none;
            return app::arisa::AboutPage(*strings, parts.contributors ? *parts.contributors : none);
        }
        case Page::General: return GeneralSection(model, help, *strings);
        case Page::Picture: break;
        case Page::Controls: return ControlsSection(model, help, *strings);
        case Page::Updates: return UpdatesSection(model, help, *strings);
        case Page::Network:
            return structure::Form(network::ui::NetworkSection(model, help, *strings),
                network::ui::HolepunchSection(model, help, *strings),
                network::ui::NatSection(*parts.nat, help, *strings),
                network::ui::TunnelSection(*parts.tunnel, *strings))
                .on_appear([tunnel = parts.tunnel] { tunnel->refresh(); });
        case Page::Debug: return DebugSection(model, help, *strings);
        case Page::Config: return ConfigPage(model, *strings);
        case Page::PowerUser: return PowerUserSection(model, help, *strings);
        case Page::Developer: return DeveloperSection(model, help, *strings);
    }
    return PictureSection(*parts.picture, model, help, *strings);
}

auto SettingsScreen::detailTitle(const SettingsModel::Status& status) const -> std::string
{
    switch (status.detail)
    {
        case SettingsModel::Detail::Mapping: return strings->text("akira/remap/title");
        case SettingsModel::Detail::Pad: return status.pad < status.pads.size() ? status.pads[status.pad].label : std::string();
        case SettingsModel::Detail::Logs: return strings->text("akira/settings/dev_logs");
        case SettingsModel::Detail::DiscoveryLog: return strings->text("akira/settings/discovery_log_viewer");
        case SettingsModel::Detail::Benchmark: return strings->text("akira/benchmark/title");
        case SettingsModel::Detail::None: break;
    }
    return {};
}

auto SettingsScreen::detail(const SettingsModel::Status& status) const -> composition::Element
{
    SettingsModel* model = parts.model;
    composition::Element shown = components::Group();
    switch (status.detail)
    {
        case SettingsModel::Detail::Mapping:
            shown = components::ScrollView(play::ui::ButtonBoardView(*parts.mapping, *strings, true));
            break;
        case SettingsModel::Detail::Pad: shown = PadPage(*model, *parts.help, *strings); break;
        case SettingsModel::Detail::Logs:
            if (parts.logs)
                shown = composition::Element(log::ui::LogBrowser(*parts.logs, *strings))
                            .on_appear([logs = parts.logs] { logs->open(); });
            break;
        case SettingsModel::Detail::DiscoveryLog: shown = DiscoveryLogPage(*model, *strings); break;
        case SettingsModel::Detail::Benchmark: shown = BenchmarkPage(*model, *strings); break;
        case SettingsModel::Detail::None: break;
    }
    return std::move(shown)
        .frame({ .max_width = composition::infinity, .max_height = composition::infinity,
            .alignment = composition::Alignment::top_leading })
        .id(composition::ElementKey{ "settings.detail" });
}

auto SettingsScreen::header(composition::Context& context, Page shown, const SettingsModel::Status& status) const
    -> composition::Element
{
    const composition::ResetFocusAction enter = context.environment(components::Environment::reset_focus);
    SettingsModel* model = parts.model;
    const bool nested = status.detail != SettingsModel::Detail::None;
    std::vector<composition::Element> items;
    if (nested)
        items.push_back(components::Button([model] { model->close(); },
            components::Image(components::Image::SystemName{ "arrow_back" }).frame({ .width = headerIcon, .height = headerIcon }))
                .button_style(components::ButtonStyle::glass(theme::Glass::clear()))
                .button_border_shape(components::ButtonBorderShape::circle())
                .id(composition::ElementKey{ "settings.detail.back" }));
    items.push_back(components::Text(title(shown))
                        .font(theme::Font::title3)
                        .font_weight(nested ? theme::Font::Weight::medium : theme::Font::Weight::semibold)
                        .foreground_style(nested ? theme::ColourRole::secondary_label : theme::ColourRole::label)
                        .line_limit(1));
    if (nested)
    {
        items.push_back(components::Image(components::Image::SystemName{ "chevron_right" })
                            .foreground_style(theme::ColourRole::secondary_label));
        items.push_back(components::Text(detailTitle(status))
                            .font(theme::Font::title3)
                            .font_weight(theme::Font::Weight::semibold)
                            .line_limit(1));
    }
    items.push_back(components::Spacer());
    items.push_back(components::Button(
        [held = shell, model, enter, home = home] {
            model->close();
            held->showSettings(false);
            enter(home);
        },
        components::Image(components::Image::SystemName{ "close" }).frame({ .width = headerIcon, .height = headerIcon }))
            .button_style(components::ButtonStyle::glass(theme::Glass::clear()))
            .button_border_shape(components::ButtonBorderShape::circle())
            .id(composition::ElementKey{ "settings.close" }));
    return components::HStack(components::HStackOptions{ .spacing = theme::Space{ 8.0F } }, std::move(items))
        .padding(theme::Insets::symmetric(theme::Space{ nested ? 0.0F : formInset }, theme::Space{ 0.0F }))
        .frame({ .max_width = composition::infinity, .min_height = headerHeight })
        .focus_section();
}

auto SettingsScreen::entry(composition::Context& context, const List& list, std::size_t index) const -> composition::Element
{
    const composition::ResetFocusAction enter = context.environment(components::Environment::reset_focus);
    const composition::Namespace::ID body = context.namespace_id(bodyFocus);
    const Page shown = list.pages[index];
    const bool selected = index == list.current;
    const theme::ColourRole ink = selected ? theme::ColourRole::label
        : developerTool(shown)             ? theme::ColourRole::tertiary_label
                                           : theme::ColourRole::secondary_label;
    std::vector<composition::Element> label;
    label.push_back(components::Image(components::Image::SystemName{ symbol(shown) })
                        .font(theme::Font::system(entryIconSize, theme::Font::Weight::medium))
                        .foreground_style(ink)
                        .frame({ .width = entryIconColumn, .height = entryIconColumn }));
    if (!list.compact)
        label.push_back(components::Text(title(shown))
                            .font(theme::Font::callout)
                            .font_weight(theme::Font::Weight::medium)
                            .foreground_style(ink)
                            .line_limit(1));
    composition::Element row =
        components::HStack(components::HStackOptions{ .alignment = components::VerticalAlignment::center,
                               .spacing = theme::Space{ 12.0F } },
            std::move(label))
            .padding(theme::Insets::symmetric(theme::Space{ list.compact ? 0.0F : entryInset }, theme::Space{ 0.0F }))
            .frame({ .max_width = composition::infinity, .min_height = entryHeight,
                .alignment = list.compact ? composition::Alignment::center : composition::Alignment::leading })
            .background(theme::ColourValue(theme::ColourRole::accent).opacity(selected ? selectedOpacity : 0.0F),
                theme::Shape::rounded(entryRadius));
    return components::Button(
        [model = parts.model, chosen = list.chosen, shown, selected, enter, body] {
            if (!selected)
            {
                model->close();
                chosen.set(shown);
            }
            enter(body);
        },
        std::move(row))
        .button_style(components::ButtonStyle::plain())
        .content_shape(composition::ContentShapeKinds::interaction | composition::ContentShapeKinds::focus_effect,
            theme::Shape::rounded(entryRadius))
        .focused(list.focus, index)
        .id(composition::ElementKey{ "settings.page." + std::to_string(static_cast<int>(shown)) });
}

auto SettingsScreen::categories(composition::Context& context, const List& list) const -> composition::Element
{
    const composition::ResetFocusAction enter = context.environment(components::Environment::reset_focus);
    SettingsModel* model = parts.model;
    std::vector<composition::Element> entries;
    for (std::size_t index = 0; index < list.pages.size(); ++index)
    {
        if (developerTool(list.pages[index]) && (index == 0 || !developerTool(list.pages[index - 1])))
            entries.push_back(components::Divider());
        entries.push_back(entry(context, list, index));
    }
    std::vector<composition::Element> column;
    if (!list.compact)
        column.push_back(components::Text(strings->text("akira/tabs/settings"))
                             .font(theme::Font::title)
                             .font_weight(theme::Font::Weight::bold)
                             .line_limit(1)
                             .padding(theme::Edge::leading, theme::Space{ entryInset }));
    column.push_back(components::ScrollView(components::VStack(
        components::VStackOptions{ .alignment = components::HorizontalAlignment::leading, .spacing = theme::Space{ entrySpacing } },
        std::move(entries))));
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ 10.0F } },
        std::move(column))
        .frame({ .width = list.compact ? compactListWidth : listWidth, .max_height = composition::infinity,
            .alignment = composition::Alignment::top_leading })
        .focus_section()
        .default_focus(list.focus, list.current, composition::DefaultFocusEvaluationPriority::user_initiated)
        .on_change(list.focus.get(),
            [model, pages = list.pages, chosen = list.chosen](
                const std::optional<std::size_t>&, const std::optional<std::size_t>& now) {
                if (!now || *now >= pages.size() || pages[*now] == chosen.get())
                    return;
                model->close();
                chosen.set(pages[*now]);
            })
        .on_exit_command(strings->text("akira/common/close"),
            [held = shell, model, enter, home = home] {
                model->close();
                held->showSettings(false);
                enter(home);
            })
        .id(composition::ElementKey{ "settings.pages" });
}

auto SettingsScreen::presented(composition::Element screen, const SettingsModel::Status& status) const
    -> composition::Element
{
    SettingsModel* model = parts.model;
    const SettingsModel::Entry asked = status.entry;
    composition::Binding<bool> entering([model] { return model->view().get().entry != SettingsModel::Entry::None; },
        [model](bool open) {
            if (!open)
                model->dismissEntry();
        });
    composition::Binding<bool> rejected([model] { return model->view().get().rejected != SettingsModel::Entry::None; },
        [model](bool open) {
            if (!open)
                model->dismissRejection();
        });
    composition::Binding<bool> updating([model] { return model->view().get().offered || model->view().get().install.has_value(); },
        [model](bool open) {
            if (open)
                return;
            if (model->view().get().install)
                model->dismissInstall();
            else
                model->dismissOffer();
        });
    const std::string rejection = strings->text(EntrySheet::rejectionKey(status.rejected));
    return std::move(screen)
        .sheet(std::move(entering),
            [model, asked, words = strings] {
                return composition::Element(EntrySheet(asked, *model, *words))
                    .presentation_sizing(composition::PresentationSizing::fitted);
            })
        .alert(rejection, std::move(rejected),
            [model, ok = strings->text("akira/common/ok")] {
                return components::Button(ok, components::ButtonRole::cancel, [model] { model->dismissRejection(); });
            })
        .sheet(std::move(updating),
            [model, update = status.update.value_or(Maintenance::UpdateCheck{}), install = status.install, words = strings] {
                return composition::Element(UpdateSheet(update, install, *model, *words))
                    .presentation_sizing(composition::PresentationSizing::fitted)
                    .interactive_dismiss_disabled();
            });
}

auto SettingsScreen::body(composition::Context& context) const -> composition::Element
{
    const SettingsModel::Status& status = context.read(parts.model->view());
    const std::vector<Page> shown = pages(*parts.model);
    const auto chosen = context.state(page);
    const Page current = std::ranges::contains(shown, chosen.get()) ? chosen.get() : Page::About;
    const auto measured = context.state(available);
    const auto focus = context.state(entryFocus);
    const std::size_t index = static_cast<std::size_t>(std::ranges::find(shown, current) - shown.begin());
    const List list{ .pages = shown,
        .current = index,
        .compact = measured.get() > 0.0F && measured.get() < compactBelow,
        .chosen = chosen,
        .focus = focus };
    const float beside = (list.compact ? compactListWidth : listWidth) + columnGap;
    const std::optional<float> width = measured.get() > beside
        ? std::optional(std::min(pageMaxWidth, measured.get() - beside))
        : std::nullopt;
    SettingsModel* model = parts.model;
    const bool nested = status.detail != SettingsModel::Detail::None;
    composition::Element body = nested ? detail(status) : content(current);
    composition::Element column =
        components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                               .spacing = theme::Space{ 10.0F } },
            header(context, current, status),
            std::move(body)
                .form_style(structure::FormStyle::cards())
                .toggle_style(controls::ToggleStyle::checkbox())
                .scroll_content_background(composition::Visibility::hidden)
                .frame({ .width = width, .max_height = composition::infinity, .alignment = composition::Alignment::top_leading })
                .focus_scope(context.namespace_id(bodyFocus))
                .focus_section())
            .frame({ .width = width, .max_height = composition::infinity, .alignment = composition::Alignment::top_leading })
            .on_exit_command(strings->text("akira/common/back"), [model, nested, focus, index] {
                if (nested)
                    model->close();
                else
                    focus.set(index);
            });
    composition::Element screen =
        components::HStack(components::HStackOptions{ .alignment = components::VerticalAlignment::top,
                               .spacing = theme::Space{ columnGap } },
            categories(context, list), std::move(column))
            .frame({ .max_width = composition::infinity, .max_height = composition::infinity,
                .alignment = composition::Alignment::top_leading })
            .on_geometry_change(
                std::type_identity<float>{}, [](const composition::GeometryProxy& proxy) { return proxy.size().width; },
                [measured](const float& width) { measured.set(width); })
            .on_command(provider::Button::l, strings->text("akira/settings/previous_page"),
                [chosen, shown, current, model, focus] { SettingsScreen::turn(chosen, focus, *model, shown, current, -1); })
            .on_command(provider::Button::r, strings->text("akira/settings/next_page"),
                [chosen, shown, current, model, focus] { SettingsScreen::turn(chosen, focus, *model, shown, current, 1); })
            .on_disappear([model] { model->close(); })
            .id(composition::ElementKey{ "settings.panel" });
    return presented(std::move(screen), status);
}

}
