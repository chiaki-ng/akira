#pragma once

#include <vector>

#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>
#include <arisa/composition/focus_binding.hpp>
#include <arisa/composition/focus_state.hpp>
#include <arisa/composition/namespace.hpp>
#include <arisa/composition/state_handle.hpp>
#include <arisa/composition/state_key.hpp>

#include "accounts/ui/account_model.hpp"
#include "app/arisa/shell_model.hpp"
#include "app/strings.hpp"
#include "log/ui/log_shelf.hpp"
#include "network/ui/nat_check.hpp"
#include "network/ui/tunnel_control.hpp"
#include "play/ui/mapping.hpp"
#include "settings/help_catalog.hpp"
#include "settings/ui/picture_options.hpp"
#include "settings/ui/settings_model.hpp"

namespace akira::settings::ui {

class SettingsScreen final : public ::arisa::composition::Component {
public:
    enum class Page { Account, General, Picture, Controls, Updates, Network, Debug, Config, PowerUser, Developer, BuildInfo, About };

    struct Parts {
        PictureOptions* picture = nullptr;
        SettingsModel* model = nullptr;
        play::ui::Mapping* mapping = nullptr;
        network::ui::NatCheck* nat = nullptr;
        network::ui::TunnelControl* tunnel = nullptr;
        const HelpCatalog* help = nullptr;
        accounts::ui::AccountModel* accounts = nullptr;
        log::ui::LogShelf* logs = nullptr;
        const std::vector<std::string>* contributors = nullptr;

        friend bool operator==(const Parts&, const Parts&) = default;
    };

    static constexpr float pageMaxWidth = 1120.0F;
    static constexpr float listWidth = 240.0F;
    static constexpr float compactListWidth = 60.0F;
    static constexpr float compactBelow = 800.0F;
    static constexpr float columnGap = 20.0F;
    static constexpr float entryHeight = 44.0F;
    static constexpr float entrySpacing = 4.0F;
    static constexpr float entryInset = 14.0F;
    static constexpr float entryRadius = 13.0F;
    static constexpr float entryIconSize = 18.0F;
    static constexpr float entryIconColumn = 24.0F;
    static constexpr float selectedOpacity = 0.22F;
    static constexpr float headerHeight = 40.0F;
    static constexpr float headerIcon = 20.0F;
    static constexpr float formInset = 20.0F;
    static constexpr ::arisa::composition::StateKey<float> available{ "settings-width", 0.0F };

    static constexpr ::arisa::composition::StateKey<Page> page{ "settings-page", Page::About };
    static constexpr ::arisa::composition::FocusState<std::size_t> entryFocus{ "settings-entry-focus" };
    static constexpr ::arisa::composition::Namespace bodyFocus{ "settings-body" };

    SettingsScreen(Parts parts, const app::Strings& strings, app::arisa::ShellModel& shell,
        ::arisa::composition::Namespace::ID home);

    bool operator==(const SettingsScreen& other) const = default;

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

    static auto pages(const SettingsModel& model) -> std::vector<Page>;
    static auto next(const std::vector<Page>& shown, Page current, int step) -> Page;

private:
    static void turn(const ::arisa::composition::StateHandle<Page>& chosen,
        const ::arisa::composition::FocusBinding<std::size_t>& focus, SettingsModel& model, const std::vector<Page>& shown,
        Page current, int step);
    struct List {
        std::vector<Page> pages;
        std::size_t current = 0;
        bool compact = false;
        ::arisa::composition::StateHandle<Page> chosen;
        ::arisa::composition::FocusBinding<std::size_t> focus;
    };

    auto categories(::arisa::composition::Context& context, const List& list) const -> ::arisa::composition::Element;
    auto entry(::arisa::composition::Context& context, const List& list, std::size_t index) const
        -> ::arisa::composition::Element;
    auto header(::arisa::composition::Context& context, Page shown, const SettingsModel::Status& status) const
        -> ::arisa::composition::Element;
    auto content(Page shown) const -> ::arisa::composition::Element;
    auto detail(const SettingsModel::Status& status) const -> ::arisa::composition::Element;
    auto detailTitle(const SettingsModel::Status& status) const -> std::string;
    auto presented(::arisa::composition::Element screen, const SettingsModel::Status& status) const
        -> ::arisa::composition::Element;
    auto title(Page shown) const -> std::string;
    static auto symbol(Page shown) -> std::string;
    static auto developerTool(Page shown) -> bool;

    Parts parts;
    const app::Strings* strings;
    app::arisa::ShellModel* shell;
    ::arisa::composition::Namespace::ID home;
};

}
