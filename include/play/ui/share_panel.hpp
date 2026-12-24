#pragma once

#include <functional>
#include <string>
#include <vector>

#include <arisa/composition/component.hpp>
#include <arisa/composition/context.hpp>
#include <arisa/composition/element.hpp>
#include <arisa/composition/state_handle.hpp>
#include <arisa/composition/state_key.hpp>

#include "app/strings.hpp"
#include "play/ui/share_model.hpp"

namespace akira::play::ui {

class SharePanel final : public ::arisa::composition::Component {
public:
    static const ::arisa::composition::StateKey<std::string> guestAddress;
    static const ::arisa::composition::StateKey<std::string> guestPort;
    static constexpr float portWidth = 130.0F;
    static constexpr float rowSpacing = 10.0F;
    static constexpr float listHeight = 330.0F;

    SharePanel(ShareModel& share, const app::Strings& strings);

    bool operator==(const SharePanel& other) const = default;

    auto body(::arisa::composition::Context& context) const -> ::arisa::composition::Element override;

private:
    auto opening() const -> ::arisa::composition::Element;
    auto holepunch(const share::Holepunch& punch, ::arisa::composition::StateHandle<std::string> typed,
        ::arisa::composition::StateHandle<std::string> typedPort) const
        -> std::vector<::arisa::composition::Element>;
    auto port(const share::ShareTable::Hosting& hosting) const -> std::vector<::arisa::composition::Element>;
    auto hint(std::string text) const -> ::arisa::composition::Element;
    auto idle() const -> ::arisa::composition::Element;
    auto hosting(const ShareModel::View& view, ::arisa::composition::StateHandle<std::string> typed,
        ::arisa::composition::StateHandle<std::string> typedPort) const -> ::arisa::composition::Element;
    auto row(const ShareModel::Row& shown, std::size_t number) const -> ::arisa::composition::Element;
    auto profiles(const ShareModel::View& view) const -> ::arisa::composition::Element;
    auto fact(const char* key, std::string value) const -> ::arisa::composition::Element;
    static auto failureKey(ShareModel::Failure failure) -> const char*;
    static auto tone(SeatBoard::Tone shown) -> ::arisa::theme::ColourValue;
    static auto action(std::string label, std::string key, std::function<void()> perform) -> ::arisa::composition::Element;

    ShareModel* share;
    const app::Strings* strings;
};

}
