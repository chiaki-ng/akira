#include "play/ui/share_screen.hpp"

#include <arisa/components/button.hpp>
#include <arisa/components/button_style.hpp>
#include <arisa/components/control_size.hpp>
#include <arisa/components/environment.hpp>
#include <arisa/components/glass_panel.hpp>
#include <arisa/components/hstack.hpp>
#include <arisa/components/panel_radius.hpp>
#include <arisa/components/scroll_view.hpp>
#include <arisa/components/text.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/composition/binding.hpp>
#include <arisa/controls/text_field.hpp>
#include <arisa/provider/text_input/text_input_traits.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include <utility>
#include <vector>

#include "app/ui/pill.hpp"

namespace akira::play::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;
namespace provider = ::arisa::provider;
namespace theme = ::arisa::theme;

const composition::StateKey<std::optional<std::string>> ShareScreen::host{ "share-join-host", std::nullopt };
const composition::StateKey<std::optional<std::string>> ShareScreen::port{ "share-join-port", std::nullopt };
const composition::StateKey<std::optional<std::string>> ShareScreen::code{ "share-join-code", std::nullopt };

ShareScreen::ShareScreen(ShareJoin& model, const app::Strings& strings)
    : model(&model)
    , strings(&strings)
{
}

auto ShareScreen::card(composition::Element content, const char* key) -> composition::Element
{
    return std::move(content)
        .padding(theme::Space{ cardPadding })
        .frame({ .width = width, .alignment = composition::Alignment::leading })
        .glass_panel(components::PanelRadius::large)
        .id(composition::ElementKey{ key });
}

auto ShareScreen::heading(const char* title, const char* hint) const -> composition::Element
{
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ 6.0F } },
        components::HStack(components::HStackOptions{ .spacing = theme::Space{ 10.0F } },
            components::Text(strings->text(title)).font(theme::Font::title2).font_weight(theme::Font::Weight::semibold),
            app::ui::Pill(strings->text("akira/common/experimental"))),
        components::Text(strings->text(hint)).font(theme::Font::callout).foreground_style(theme::ColourRole::secondary_label));
}

auto ShareScreen::kept(composition::StateHandle<std::optional<std::string>> typed, std::string shown)
    -> composition::Binding<std::string>
{
    return composition::Binding<std::string>([shown = std::move(shown)] { return shown; },
        [typed](std::string value) { typed.set(std::optional(std::move(value))); });
}

auto ShareScreen::joining(const ShareJoin::View& view, composition::StateHandle<std::optional<std::string>> typedHost,
    composition::StateHandle<std::optional<std::string>> typedPort,
    composition::StateHandle<std::optional<std::string>> typedCode) const -> composition::Element
{
    const std::string address = typedHost.get().value_or(view.host);
    const std::string chosenPort = typedPort.get().value_or(view.port);
    const std::string joinCode = typedCode.get().value_or(view.code);
    const bool ready = !address.empty() && !joinCode.empty();
    auto submit = [held = model, address, chosenPort, joinCode, ready] {
        if (ready)
            held->submit(address, chosenPort, joinCode);
    };
    std::vector<composition::Element> rows;
    rows.push_back(heading("akira/share/join", "akira/share/join_hint"));
    rows.push_back(components::HStack(components::HStackOptions{ .spacing = theme::Space{ 10.0F } },
        controls::TextField(strings->text("akira/share/address"), kept(typedHost, address),
            controls::TextFieldOptions{ .prompt = strings->text("akira/share/address") })
            .keyboard_type(provider::KeyboardType::numbers_and_punctuation)
            .labels_hidden()
            .id(composition::ElementKey{ "share.join.address" }),
        controls::TextField(strings->text("akira/share/port"), kept(typedPort, chosenPort),
            controls::TextFieldOptions{ .prompt = strings->text("akira/share/port") })
            .keyboard_type(provider::KeyboardType::number_pad)
            .labels_hidden()
            .frame({ .width = portWidth })
            .id(composition::ElementKey{ "share.join.port" })));
    rows.push_back(controls::TextField(strings->text("akira/share/code"), kept(typedCode, joinCode),
        controls::TextFieldOptions{ .prompt = strings->text("akira/share/code") })
                       .labels_hidden()
                       .id(composition::ElementKey{ "share.join.code" }));
    if (view.problem)
        rows.push_back(components::Text(strings->text(
                           view.problem == ShareJoin::Problem::Address ? "akira/share/bad_address" : "akira/share/bad_code"))
                           .font(theme::Font::callout)
                           .foreground_style(theme::ColourRole::red)
                           .id(composition::ElementKey{ "share.join.problem" }));
    rows.push_back(components::Button(strings->text("akira/couch/join"), submit)
                       .button_style(components::ButtonStyle::glass_prominent())
                       .control_size(components::ControlSize::large)
                       .disabled(!ready)
                       .id(composition::ElementKey{ "share.join.submit" }));
    return card(components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                       .spacing = theme::Space{ spacing } },
                    std::move(rows)),
        "share.join");
}

auto ShareScreen::hosting() const -> composition::Element
{
    return card(heading("akira/share/host", "akira/share/host_steps"), "share.host-steps");
}

auto ShareScreen::body(composition::Context& context) const -> composition::Element
{
    const ShareJoin::View& view = context.read(model->view());
    const auto typedHost = context.state(host);
    const auto typedPort = context.state(port);
    const auto typedCode = context.state(code);
    return components::ScrollView(components::VStack(
        components::VStackOptions{ .alignment = components::HorizontalAlignment::leading, .spacing = theme::Space{ spacing } },
        joining(view, typedHost, typedPort, typedCode), hosting())
                                      .frame({ .max_width = composition::infinity, .alignment = composition::Alignment::top_leading }))
        .frame({ .max_width = composition::infinity, .max_height = composition::infinity })
        .id(composition::ElementKey{ "share.screen" });
}

}
