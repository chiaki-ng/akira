#pragma once

#include <string>

#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>

namespace akira::app::ui {

class Pill final : public ::arisa::composition::Component {
public:
    explicit Pill(std::string text);

    bool operator==(const Pill& other) const = default;

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

private:
    std::string text;
};

}
