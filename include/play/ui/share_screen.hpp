#pragma once

#include <optional>
#include <string>

#include <arisa/composition/binding.hpp>
#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>
#include <arisa/composition/state_handle.hpp>
#include <arisa/composition/state_key.hpp>

#include "app/strings.hpp"
#include "play/ui/share_join.hpp"

namespace akira::play::ui {

class ShareScreen final : public ::arisa::composition::Component {
public:
    static const ::arisa::composition::StateKey<std::optional<std::string>> host;
    static const ::arisa::composition::StateKey<std::optional<std::string>> port;
    static const ::arisa::composition::StateKey<std::optional<std::string>> code;
    static constexpr float width = 620.0F;
    static constexpr float portWidth = 170.0F;
    static constexpr float cardPadding = 24.0F;
    static constexpr float spacing = 18.0F;

    ShareScreen(ShareJoin& model, const app::Strings& strings);

    bool operator==(const ShareScreen& other) const = default;

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

private:
    auto joining(const ShareJoin::View& view, ::arisa::composition::StateHandle<std::optional<std::string>> typedHost,
        ::arisa::composition::StateHandle<std::optional<std::string>> typedPort,
        ::arisa::composition::StateHandle<std::optional<std::string>> typedCode) const -> ::arisa::composition::Element;
    static auto kept(::arisa::composition::StateHandle<std::optional<std::string>> typed, std::string shown)
        -> ::arisa::composition::Binding<std::string>;
    auto hosting() const -> ::arisa::composition::Element;
    auto heading(const char* title, const char* hint) const -> ::arisa::composition::Element;
    static auto card(::arisa::composition::Element content, const char* key) -> ::arisa::composition::Element;

    ShareJoin* model;
    const app::Strings* strings;
};

}
