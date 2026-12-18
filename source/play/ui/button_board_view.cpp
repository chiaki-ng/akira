#include "play/ui/button_board_view.hpp"

#include <arisa/async/awaitables.hpp>
#include <arisa/components/button.hpp>
#include <arisa/components/button_sizing.hpp>
#include <arisa/components/button_style.hpp>
#include <arisa/components/environment.hpp>
#include <arisa/components/group.hpp>
#include <arisa/components/hstack.hpp>
#include <arisa/components/image.hpp>
#include <arisa/components/lazy_vgrid.hpp>
#include <arisa/components/shape_view.hpp>
#include <arisa/components/divider.hpp>
#include <arisa/composition/content_shape_kinds.hpp>
#include <arisa/components/spacer.hpp>
#include <arisa/components/text.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/composition/binding.hpp>
#include <arisa/controls/toggle.hpp>
#include <arisa/presentation/presentations.hpp>
#include <arisa/composition/command_options.hpp>
#include <arisa/provider/input/buttons.hpp>
#include <arisa/structure/callout_board.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/theme/glass.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include <chrono>
#include <iterator>
#include <utility>

#include "play/combo_capture.hpp"
#include "play/remap_target.hpp"

namespace akira::play::ui {

namespace async = ::arisa::async;
namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;
namespace motion = ::arisa::motion;
namespace provider = ::arisa::provider;
namespace structure = ::arisa::structure;
namespace theme = ::arisa::theme;

ButtonBoardView::ButtonBoardView(Mapping& mapping, const app::Strings& strings, bool art)
    : mapping(&mapping)
    , strings(&strings)
    , art(art)
{
}

auto ButtonBoardView::body(composition::Context& context) const -> composition::Element
{
    const Mapping::Status& status = context.read(mapping->view());
    const settings::ui::ControlOptions::Values& values = context.read(mapping->options().view());
    Mapping* held = mapping;
    composition::Binding<bool> capturing([held] { return held->view().get().capturing.has_value(); },
        [held](bool open) {
            if (!open)
                held->cancel();
        });
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ 22.0F } },
        callouts().focus_section().id(composition::ElementKey{ "board.chips" }),
        touchpad(values),
        toggles(values),
        components::Button(strings->text("akira/remap/reset_all"), components::Image::SystemName{ "restart_alt" },
            [held] { held->resetAll(); })
            .button_style(components::ButtonStyle::glass(theme::Glass::clear()))
            .id(composition::ElementKey{ "board.reset" }))
        .padding(theme::Edge::bottom, theme::Space{ bottomRoom })
        .sheet(std::move(capturing), [held, words = strings, status] {
            return captureSheet(held, words, status).presentation_sizing(composition::PresentationSizing::fitted);
        });
}

auto ButtonBoardView::callouts() const -> composition::Element
{
    if (!art)
    {
        std::vector<composition::Element> chips;
        for (const ButtonBoard::Target& target : ButtonBoard::targets())
            if (target.side != ButtonBoard::Side::Touchpad)
                chips.push_back(chip(target, false));
        return grid(std::move(chips));
    }
    std::vector<structure::CalloutBoard::Callout> placed;
    for (const ButtonBoard::Target& target : ButtonBoard::targets())
        if (target.side != ButtonBoard::Side::Touchpad)
        {
            const bool leading = anchor(target.key).x < 0.5F;
            placed.push_back(structure::CalloutBoard::Callout{ .chip = chip(target, leading),
                .anchor = anchor(target.key),
                .side = leading ? structure::CalloutBoard::Side::leading : structure::CalloutBoard::Side::trailing });
        }
    return structure::CalloutBoard(components::Image("img/ps5/dualsense.png").resizable().aspect_ratio(artAspect),
        std::move(placed),
        structure::CalloutBoard::Options{ .art = { .width = artWidth, .height = artWidth / artAspect },
            .column_width = chipWidth,
            .gap = leaderGap,
            .chip_height = chipHeight,
            .chip_spacing = chipSpacing });
}

auto ButtonBoardView::anchor(RemapTarget key) -> motion::UnitPoint
{
    switch (key)
    {
        case RemapTarget::Cross: return { 0.809F, 0.407F };
        case RemapTarget::Moon: return { 0.884F, 0.296F };
        case RemapTarget::Box: return { 0.735F, 0.296F };
        case RemapTarget::Pyramid: return { 0.809F, 0.186F };
        case RemapTarget::Share: return { 0.264F, 0.128F };
        case RemapTarget::Ps: return { 0.495F, 0.495F };
        case RemapTarget::Options: return { 0.733F, 0.120F };
        case RemapTarget::L3: return { 0.337F, 0.500F };
        case RemapTarget::R3: return { 0.661F, 0.500F };
        case RemapTarget::L1: return { 0.238F, 0.067F };
        case RemapTarget::R1: return { 0.761F, 0.067F };
        case RemapTarget::L2: return { 0.171F, 0.033F };
        case RemapTarget::R2: return { 0.828F, 0.033F };
        case RemapTarget::Touchpad: return { 0.499F, 0.189F };
        case RemapTarget::DpadLeft: return { 0.130F, 0.295F };
        case RemapTarget::DpadRight: return { 0.243F, 0.295F };
        case RemapTarget::DpadUp: return { 0.186F, 0.212F };
        case RemapTarget::DpadDown: return { 0.186F, 0.376F };
        case RemapTarget::SwipeUp:
        case RemapTarget::SwipeDown:
        case RemapTarget::SwipeLeft:
        case RemapTarget::SwipeRight: break;
    }
    return { 0.5F, 0.5F };
}

auto ButtonBoardView::grid(std::vector<composition::Element> chips) const -> composition::Element
{
    return components::LazyVGrid(
        components::LazyVGridOptions{
            .columns = { components::GridItem{ components::GridItem::Size::adaptive(gridMinimum), theme::Space{ 10.0F } } },
            .alignment = components::HorizontalAlignment::leading,
            .spacing = theme::Space{ 10.0F } },
        std::move(chips));
}

auto ButtonBoardView::glyphs(const app::Strings& strings, const std::vector<std::uint64_t>& combo, float size)
    -> composition::Element
{
    if (combo.empty())
        return components::Text(strings.text("akira/remap/not_mapped"))
            .font(theme::Font::caption)
            .line_limit(1)
            .foreground_style(theme::ColourRole::tertiary_label);
    std::vector<composition::Element> parts;
    for (std::size_t index = 0; index < combo.size(); ++index)
    {
        if (index > 0)
            parts.push_back(components::Text("+").font(theme::Font::caption).foreground_style(theme::ColourRole::secondary_label));
        const std::string_view path = ButtonBoard::image(combo[index]);
        if (path.empty())
            parts.push_back(components::Text(std::string(ButtonBoard::label(combo[index]))).font(theme::Font::callout));
        else
            parts.push_back(components::Image(std::string(path))
                    .resizable()
                    .rendering_mode(components::Image::TemplateRenderingMode::template_)
                    .frame({ .width = size, .height = size }));
    }
    return components::HStack(components::HStackOptions{ .spacing = theme::Space{ 4.0F } }, std::move(parts))
        .foreground_style(theme::ColourRole::label);
}

auto ButtonBoardView::chip(const ButtonBoard::Target& target, bool leading) const -> composition::Element
{
    Mapping* held = mapping;
    const RemapTarget key = target.key;
    const bool clash = mapping->board().conflicts(key);
    const bool changed = !mapping->board().isDefault(key);
    composition::Element action = components::HStack(components::HStackOptions{ .spacing = theme::Space{ 6.0F } },
        components::Image(std::string(target.image))
            .resizable()
            .rendering_mode(components::Image::TemplateRenderingMode::template_)
            .foreground_style(theme::ColourRole::secondary_label)
            .frame({ .width = targetSize, .height = targetSize }),
        components::Text(strings->text(target.name)).font(theme::Font::callout.weight(theme::Font::Weight::medium)).line_limit(1));
    composition::Element value = glyphs(*strings, mapping->board().mapping(key), glyphSize);
    composition::Element row = leading
        ? components::HStack(components::HStackOptions{ .spacing = theme::Space{ 8.0F } }, std::move(value),
              components::Spacer(), std::move(action))
        : components::HStack(components::HStackOptions{ .spacing = theme::Space{ 8.0F } }, std::move(action),
              components::Spacer(), std::move(value));
    const theme::ColourValue edge = clash ? theme::ColourValue(theme::ColourRole::red)
        : changed                         ? theme::ColourValue(theme::ColourRole::accent).opacity(0.55F)
                                          : theme::ColourValue(theme::ColourRole::label).opacity(0.12F);
    return components::Button([held, key] { held->capture(key); },
        std::move(row)
            .padding(theme::Edge::horizontal, theme::Space{ 10.0F })
            .frame({ .height = chipHeight, .max_width = composition::infinity })
            .background(theme::ColourValue(theme::ColourRole::system_background).opacity(0.7F), theme::Shape::rounded(chipCorner))
            .overlay(components::ShapeView(theme::Shape::rounded(chipCorner)).stroke_border(edge, clash || changed ? 2.0F : 1.0F)))
        .button_style(components::ButtonStyle::plain())
        .content_shape(composition::ContentShapeKinds::interaction | composition::ContentShapeKinds::focus_effect,
            theme::Shape::rounded(chipCorner))
        .on_command(provider::Button::x, strings->text("akira/remap/reset_one"), [held, key] { held->reset(key); },
            composition::CommandOptions{ .hold = resetHold })
        .id(composition::ElementKey{ "board.chip." + std::string(target.name) });
}

auto ButtonBoardView::enabled(RemapTarget key, const settings::ui::ControlOptions::Values& values) const -> bool
{
    if (key == RemapTarget::SwipeUp)
        return values.swipeUp;
    if (key == RemapTarget::SwipeDown)
        return values.swipeDown;
    if (key == RemapTarget::SwipeLeft)
        return values.swipeLeft;
    if (key == RemapTarget::SwipeRight)
        return values.swipeRight;
    return values.touchpad;
}

auto ButtonBoardView::toggle(RemapTarget key, const std::string& label, bool on) const -> composition::Element
{
    using Swipe = settings::ui::ControlOptions::Swipe;
    settings::ui::ControlOptions* options = &mapping->options();
    return controls::Toggle(label,
        composition::Binding<bool>([on] { return on; },
            [options, key](bool value) {
                if (key == RemapTarget::SwipeUp)
                    options->setSwipe(Swipe::Up, value);
                else if (key == RemapTarget::SwipeDown)
                    options->setSwipe(Swipe::Down, value);
                else if (key == RemapTarget::SwipeLeft)
                    options->setSwipe(Swipe::Left, value);
                else if (key == RemapTarget::SwipeRight)
                    options->setSwipe(Swipe::Right, value);
                else
                    options->setTouchpad(value);
            }))
        .padding(theme::Insets{ .top = theme::Space{ 10.0F }, .leading = theme::Space{ 16.0F },
            .bottom = theme::Space{ 10.0F }, .trailing = theme::Space{ 16.0F } })
        .id(composition::ElementKey{ "board.enabled." + std::to_string(remapKey(key)) });
}

auto ButtonBoardView::touchpad(const settings::ui::ControlOptions::Values&) const -> composition::Element
{
    std::vector<composition::Element> chips;
    for (const ButtonBoard::Target& target : ButtonBoard::targets())
        if (target.side == ButtonBoard::Side::Touchpad)
            chips.push_back(chip(target, false));
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::Space{ 10.0F } },
        components::Text(strings->text("akira/settings/touchpad_heading"))
            .font(theme::Font::headline),
        grid(std::move(chips)).focus_section());
}

auto ButtonBoardView::toggles(const settings::ui::ControlOptions::Values& values) const -> composition::Element
{
    std::vector<composition::Element> rows;
    for (const ButtonBoard::Target& target : ButtonBoard::targets())
    {
        if (target.side != ButtonBoard::Side::Touchpad)
            continue;
        if (!rows.empty())
            rows.push_back(components::Divider().padding(theme::Edge::leading, theme::Space{ 16.0F }));
        rows.push_back(toggle(target.key, strings->text(target.name), enabled(target.key, values)));
    }
    return components::VStack(components::VStackOptions{ .alignment = components::HorizontalAlignment::leading,
                                  .spacing = theme::space::none },
        std::move(rows))
        .frame({ .max_width = composition::infinity })
        .background(theme::ColourRole::secondary_system_grouped_background, theme::Shape::rounded(12.0F))
        .focus_section()
        .id(composition::ElementKey{ "board.toggles" });
}

auto ButtonBoardView::captureSheet(Mapping* held, const app::Strings* strings, const Mapping::Status& status)
    -> composition::Element
{
    const ButtonBoard::Target* wanted = nullptr;
    for (const ButtonBoard::Target& target : ButtonBoard::targets())
        if (status.capturing && target.key == *status.capturing)
            wanted = &target;
    std::vector<composition::Element> row;
    for (const SwitchButton button : ComboCapture::buttons())
    {
        const std::string_view path = ButtonBoard::image(bits(button));
        if (path.empty() || button == SwitchButton::RightSL || button == SwitchButton::RightSR
            || (bits(button) >= bits(SwitchButton::StickLLeft) && bits(button) <= bits(SwitchButton::StickRDown)))
            continue;
        const std::uint64_t shown = button == SwitchButton::LeftSL ? bits(SwitchButton::LeftSL) | bits(SwitchButton::RightSL)
            : button == SwitchButton::LeftSR                       ? bits(SwitchButton::LeftSR) | bits(SwitchButton::RightSR)
                                                                   : bits(button);
        const bool lit = (status.peak & shown) != 0;
        row.push_back(components::Image(std::string(path)).resizable().frame({ .width = 30.0F, .height = 30.0F }).opacity(lit ? 1.0F : 0.2F));
    }
    std::vector<std::uint64_t> combo;
    for (int bit = 0; bit < 64; ++bit)
        if ((status.peak & (std::uint64_t{ 1 } << bit)) != 0)
            combo.push_back(std::uint64_t{ 1 } << bit);
    composition::Element caught = combo.empty()
        ? composition::Element(components::Text(strings->text("akira/remap/waiting")).font(theme::Font::title3).foreground_style(theme::ColourRole::green))
        : glyphs(*strings, combo, 40.0F);
    return components::VStack(components::VStackOptions{ .spacing = theme::Space{ 18.0F } },
        wanted ? composition::Element(components::Image(std::string(wanted->image)).resizable().frame({ .width = 72.0F, .height = 72.0F }))
               : composition::Element(components::Group()),
        components::Text(wanted ? strings->text("akira/remap/capture_prompt") + " " + strings->text(wanted->name) : std::string())
            .font(theme::Font::headline),
        std::move(caught),
        components::HStack(components::HStackOptions{ .spacing = theme::Space{ 4.0F } }, std::move(row)),
        components::Text(strings->text("akira/remap/capture_hint"))
            .font(theme::Font::footnote)
            .foreground_style(theme::ColourRole::secondary_label))
        .padding(theme::Space{ 28.0F })
        .frame({ .width = 640.0F })
        .task([held] { return poll(held); })
        .id(composition::ElementKey{ "board.capture" });
}

auto ButtonBoardView::poll(Mapping* mapping) -> async::Task<void>
{
    while (mapping->view().get().capturing)
    {
        mapping->poll();
        co_await async::sleep(std::chrono::milliseconds{ 16 });
    }
}

}
