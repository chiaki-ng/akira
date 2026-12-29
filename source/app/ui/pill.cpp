#include "app/ui/pill.hpp"

#include <arisa/components/text.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/theme/shape.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>

#include <utility>

namespace akira::app::ui {

namespace components = ::arisa::components;
namespace composition = ::arisa::composition;
namespace theme = ::arisa::theme;

Pill::Pill(std::string text)
    : text(std::move(text))
{
}

auto Pill::body(composition::Context&) const -> composition::Element
{
    return components::Text(text)
        .font(theme::Font::caption.weight(theme::Font::Weight::semibold))
        .foreground_style(theme::ColourRole::orange)
        .line_limit(1)
        .padding(theme::Insets::symmetric(theme::Space{ 8.0F }, theme::Space{ 3.0F }))
        .background(theme::ColourValue(theme::ColourRole::orange).opacity(0.16F), theme::Shape::capsule());
}

}
