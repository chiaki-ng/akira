#include "play/ui/share_panel.hpp"

#include <arisa/components/button.hpp>
#include <arisa/components/button_style.hpp>
#include <arisa/components/environment.hpp>
#include <arisa/components/hstack.hpp>
#include <arisa/components/scroll_view.hpp>
#include <arisa/components/spacer.hpp>
#include <arisa/components/text.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/composition/binding.hpp>
#include <arisa/controls/text_field.hpp>
#include <arisa/provider/text_input/text_input_traits.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/theme/glass.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>

#include "app/ui/pill.hpp"
#include "play/share/datagram.hpp"
#include "play/share/host_address.hpp"
#include "util/text_format.hpp"

namespace akira::play::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;
namespace provider = ::arisa::provider;
namespace theme = ::arisa::theme;

const composition::StateKey<std::string> SharePanel::guestAddress{ "share-guest-address", std::string() };
const composition::StateKey<std::string> SharePanel::guestPort{ "share-guest-port", std::string() };

SharePanel::SharePanel(ShareModel& share, const app::Strings& strings)
    : share(&share)
    , strings(&strings)
{
}

auto SharePanel::tone(SeatBoard::Tone shown) -> theme::ColourValue
{
    switch (shown)
    {
        case SeatBoard::Tone::Ready: return theme::ColourRole::green;
        case SeatBoard::Tone::Failed: return theme::ColourRole::red;
        case SeatBoard::Tone::Waiting: return theme::ColourRole::yellow;
        case SeatBoard::Tone::Neutral: break;
    }
    return theme::ColourRole::secondary_label;
}

auto SharePanel::action(std::string label, std::string key, std::function<void()> perform) -> composition::Element
{
    return components::Button(std::move(label), [perform = std::move(perform)] { perform(); })
        .button_style(components::ButtonStyle::glass(theme::Glass::clear()))
        .fixed_size()
        .id(composition::ElementKey{ std::move(key) });
}

auto SharePanel::fact(const char* key, std::string value) const -> composition::Element
{
    return components::HStack(components::HStackOptions{ .spacing = theme::Space{ 12.0F } },
        components::Text(strings->text(key)).font(theme::Font::callout).foreground_style(theme::ColourRole::secondary_label),
        components::Spacer(), components::Text(std::move(value)).font(theme::Font::headline.monospaced()));
}

auto SharePanel::failureKey(ShareModel::Failure failure) -> const char*
{
    switch (failure)
    {
        case ShareModel::Failure::Start: return "akira/share/start_failed";
        case ShareModel::Failure::GuestAddress: return "akira/share/bad_guest_address";
        case ShareModel::Failure::Seat: break;
    }
    return "akira/share/seat_failed";
}

auto SharePanel::hint(std::string text) const -> composition::Element
{
    return components::Text(std::move(text)).font(theme::Font::footnote).foreground_style(theme::ColourRole::secondary_label);
}

auto SharePanel::holepunch(const share::Holepunch& punch, composition::StateHandle<std::string> typed,
    composition::StateHandle<std::string> typedPort) const
    -> std::vector<composition::Element>
{
    using Address = share::Holepunch::Address;
    std::vector<composition::Element> rows;
    if (!punch.seen)
    {
        rows.push_back(hint(strings->text(
            punch.address == Address::Asking ? "akira/share/holepunch_asking" : "akira/share/holepunch_no_address")));
        return rows;
    }
    rows.push_back(fact("akira/share/port_address", share::HostAddress::withPort(*punch.seen)));
    if (punch.portsDiffer)
        rows.push_back(hint(strings->text("akira/share/holepunch_strict")));
    auto submit = [held = share, typed, typedPort] {
        held->call(typed.get(), typedPort.get());
    };
    const bool calling = punch.call == share::Holepunch::Call::Calling;
    composition::Element press = calling
        ? action(strings->text("akira/common/cancel"), "share.cancel-call", [held = share] { held->hangUp(); })
        : action(strings->text("akira/share/connect_guest"), "share.connect-guest", submit);
    rows.push_back(components::HStack(components::HStackOptions{ .spacing = theme::Space{ 10.0F } },
        controls::TextField(strings->text("akira/share/guest_address"), composition::Binding<std::string>(typed),
            controls::TextFieldOptions{ .prompt = strings->text("akira/share/guest_address") })
            .keyboard_type(provider::KeyboardType::numbers_and_punctuation)
            .labels_hidden()
            .id(composition::ElementKey{ "share.guest-address" }),
        controls::TextField(strings->text("akira/share/port"), composition::Binding<std::string>(typedPort),
            controls::TextFieldOptions{ .prompt = strings->text("akira/share/port") })
            .keyboard_type(provider::KeyboardType::number_pad)
            .labels_hidden()
            .frame({ .width = portWidth })
            .id(composition::ElementKey{ "share.guest-port" }),
        std::move(press)));
    if (calling)
        rows.push_back(hint(strings->text("akira/share/holepunch_calling")));
    else if (punch.call == share::Holepunch::Call::Unanswered)
        rows.push_back(hint(strings->text("akira/share/holepunch_unanswered")));
    else
        rows.push_back(hint(strings->text("akira/share/holepunch_hint")));
    return rows;
}

auto SharePanel::port(const share::ShareTable::Hosting& hosting) const -> std::vector<composition::Element>
{
    using Port = share::ShareTable::Port;
    std::vector<composition::Element> rows;
    switch (hosting.port)
    {
        case Port::Open:
            rows.push_back(fact("akira/share/port_address", hosting.address));
            rows.push_back(hint(strings->text("akira/share/port_open_hint")));
            break;
        case Port::Closed:
            if (!hosting.address.empty())
                rows.push_back(fact("akira/share/port_address", hosting.address));
            rows.push_back(hint(strings->format("akira/share/port_closed_hint", static_cast<int>(share::Datagram::port),
                static_cast<int>(share::Datagram::lastGuestPort), hosting.network)));
            break;
        case Port::SharedAddress:
            rows.push_back(hint(strings->text("akira/share/port_shared_hint")));
            break;
        case Port::Unused:
        case Port::Asking:
            rows.push_back(hint(strings->text("akira/share/port_searching")));
            break;
    }
    return rows;
}

auto SharePanel::opening() const -> composition::Element
{
    return components::Text(strings->text("akira/share/opening"))
        .font(theme::Font::callout)
        .foreground_style(theme::ColourRole::secondary_label)
        .id(composition::ElementKey{ "share.opening" });
}

auto SharePanel::idle() const -> composition::Element
{
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ rowSpacing } },
        components::Text(strings->text("akira/share/host_hint"))
            .font(theme::Font::callout)
            .foreground_style(theme::ColourRole::secondary_label),
        action(strings->text("akira/share/host"), "share.host", [held = share] { held->start(); }));
}

auto SharePanel::row(const ShareModel::Row& shown, std::size_t number) const -> composition::Element
{
    const std::string key = akira::text::format("{}", static_cast<std::uint32_t>(shown.guest));
    std::vector<composition::Element> parts;
    parts.push_back(components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                           .spacing = theme::Space{ 2.0F } },
        components::Text(strings->format("akira/share/guest_n", static_cast<int>(number))).font(theme::Font::headline),
        components::Text(shown.status).font(theme::Font::caption).foreground_style(tone(shown.tone)).line_limit(1))
                        .frame({ .max_width = composition::infinity, .alignment = composition::Alignment::leading }));
    if (shown.standing == ShareModel::Standing::Waiting || shown.standing == ShareModel::Standing::SharingControls)
        parts.push_back(action(strings->text("akira/share/give_seat"), "share.give." + key,
            [held = share, guest = shown.guest] { held->giveSeat(guest); }));
    else if (shown.standing == ShareModel::Standing::Seated)
        parts.push_back(action(strings->text("akira/share/share_controls"), "share.controls." + key,
            [held = share, guest = shown.guest] { held->giveSharedControls(guest); }));
    parts.push_back(action(strings->text("akira/share/remove"), "share.remove." + key,
        [held = share, guest = shown.guest] { held->remove(guest); }));
    return components::HStack(components::HStackOptions{ .spacing = theme::Space{ 12.0F } }, std::move(parts))
        .padding(theme::Insets::symmetric(theme::Space{ 12.0F }, theme::Space{ 8.0F }))
        .frame({ .max_width = composition::infinity, .min_height = 54.0F })
        .background(theme::ColourValue(theme::ColourRole::label).opacity(0.07F), theme::Shape::rounded(12.0F))
        .focus_section()
        .id(composition::ElementKey{ "share.guest." + key });
}

auto SharePanel::hosting(const ShareModel::View& view, composition::StateHandle<std::string> typed,
    composition::StateHandle<std::string> typedPort) const -> composition::Element
{
    std::vector<composition::Element> rows;
    if (!view.hosting->network.empty())
        rows.push_back(fact("akira/share/on_network", view.hosting->network));
    if (!view.hosting->tunnel.empty())
        rows.push_back(fact("akira/share/on_tunnel", view.hosting->tunnel));
    rows.push_back(fact("akira/share/code", view.hosting->code));
    if (view.way == ShareModel::Way::Holepunch && view.hosting->holepunch)
        std::ranges::move(holepunch(*view.hosting->holepunch, typed, typedPort), std::back_inserter(rows));
    else if (view.way == ShareModel::Way::Port)
        std::ranges::move(port(*view.hosting), std::back_inserter(rows));
    if (view.rows.empty())
        rows.push_back(components::Text(strings->text("akira/share/waiting"))
                           .font(theme::Font::callout)
                           .foreground_style(theme::ColourRole::secondary_label));
    for (std::size_t index = 0; index < view.rows.size(); ++index)
        rows.push_back(row(view.rows[index], index + 1));
    rows.push_back(components::HStack(
        action(strings->text("akira/share/stop"), "share.stop", [held = share] { held->stop(); }), components::Spacer())
                       .focus_section());
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ rowSpacing } },
        std::move(rows));
}

auto SharePanel::profiles(const ShareModel::View& view) const -> composition::Element
{
    std::vector<composition::Element> rows;
    rows.push_back(components::Text(strings->text(view.profiles.empty() ? "akira/couch/no_profiles" : "akira/share/choose_profile"))
                       .font(theme::Font::callout));
    for (const ShareModel::Profile& profile : view.profiles)
        rows.push_back(action(profile.label, akira::text::format("share.profile.{}", profile.id.value()),
            [held = share, id = profile.id] { held->chooseProfile(id); }));
    if (view.choosing)
        rows.push_back(action(strings->text("akira/share/share_controls"), "share.profile.controls",
            [held = share, guest = *view.choosing] { held->giveSharedControls(guest); }));
    rows.push_back(components::Text(strings->text("akira/couch/profile_requirement"))
                       .font(theme::Font::footnote)
                       .foreground_style(theme::ColourRole::secondary_label));
    rows.push_back(action(strings->text("akira/common/back"), "share.back", [held = share] { static_cast<void>(held->back()); }));
    return components::ScrollView(components::VStack(
        components::VStackOptions{ .alignment = components::HorizontalAlignment::leading, .spacing = theme::Space{ rowSpacing } },
        std::move(rows)))
        .frame({ .max_height = listHeight });
}

auto SharePanel::body(composition::Context& context) const -> composition::Element
{
    const ShareModel::View& view = context.read(share->view());
    const auto typed = context.state(guestAddress);
    const auto typedPort = context.state(guestPort);
    std::vector<composition::Element> rows;
    rows.push_back(components::HStack(components::HStackOptions{ .spacing = theme::Space{ 10.0F } },
        components::Text(strings->text("akira/share/title"))
            .font(theme::Font::title2)
            .font_weight(theme::Font::Weight::semibold),
        app::ui::Pill(strings->text("akira/common/experimental"))));
    if (view.failure)
        rows.push_back(components::Text(strings->text(failureKey(*view.failure)))
                           .font(theme::Font::callout)
                           .foreground_style(theme::ColourRole::red)
                           .id(composition::ElementKey{ "share.failure" }));
    if (view.phase == share::ShareTable::Phase::Opening)
        rows.push_back(opening());
    else if (!view.hosting)
        rows.push_back(idle());
    else if (view.choosing)
        rows.push_back(profiles(view));
    else
        rows.push_back(hosting(view, typed, typedPort));
    composition::Element panel = components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                                        .spacing = theme::Space{ 14.0F } },
        std::move(rows))
                                     .id(composition::ElementKey{ "share" });
    if (!view.choosing)
        return panel;
    return std::move(panel).on_exit_command(strings->text("akira/common/back"),
        [held = share] { static_cast<void>(held->back()); });
}

}
