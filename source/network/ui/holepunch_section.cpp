#include "network/ui/holepunch_section.hpp"

#include <cmath>
#include <vector>

#include "network/network_settings.hpp"
#include "settings/ui/setting_rows.hpp"
#include "util/text_format.hpp"

namespace akira::network::ui {

namespace composition = ::arisa::composition;
namespace controls = ::arisa::controls;

HolepunchSection::HolepunchSection(settings::ui::SettingsModel& model, const settings::HelpCatalog& help,
    const app::Strings& strings)
    : model(&model)
    , help(&help)
    , strings(&strings)
{
}

auto HolepunchSection::body(composition::Context& context) const -> composition::Element
{
    static_cast<void>(context.read(model->view()));
    const settings::ui::SettingRows rows(*model, *help, *strings);
    NetworkSettings& network = model->parts().network;
    std::vector<composition::Element> shown;
    shown.push_back(rows.toggle(rows.text("akira/settings/upnp"), "settings/upnp",
        [&network] { return network.useUpnp(); }, [&network](bool value) { network.setUseUpnp(value); }));
    shown.push_back(rows.toggle(rows.text("akira/settings/port_guessing"), "settings/portGuessing",
        [&network] { return network.portGuessing(); }, [&network](bool value) { network.setPortGuessing(value); }));
    shown.push_back(rows.slider(rows.text("akira/settings/port_guess_count"), "settings/portGuessingCount",
        controls::ClosedRange<double>{ .lower_bound = 1.0, .upper_bound = 75.0 }, 1.0,
        [&network] { return static_cast<double>(network.portGuessingCount()); },
        [&network](double value) { network.setPortGuessingCount(static_cast<int>(std::lround(value))); },
        akira::text::format("{}", network.portGuessingCount())));
    shown.push_back(rows.slider(rows.text("akira/settings/probe_socket_count"), "settings/portGuessingSocks",
        controls::ClosedRange<double>{ .lower_bound = 1.0, .upper_bound = 250.0 }, 1.0,
        [&network] { return static_cast<double>(network.portGuessingSocks()); },
        [&network](double value) { network.setPortGuessingSocks(static_cast<int>(std::lround(value))); },
        akira::text::format("{}", network.portGuessingSocks())));
    return rows.section(rows.text("akira/settings/holepunch_heading"), std::move(shown));
}

}
