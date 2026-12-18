#include "play/net_coop_settings.hpp"

#include "play/net_coop_relay.hpp"
#include "settings/settings_store.hpp"

namespace akira::play {

NetCoopSettings::NetCoopSettings(settings::SettingsStore& store)
    : store(store)
{
    read(store.loaded());
    store.attach(*this);
    NetCoopRelay::instance().setPersistCallback([this] {
        this->store.save();
    });
}

NetCoopSettings::~NetCoopSettings()
{
    NetCoopRelay::instance().setPersistCallback(nullptr);
    store.detach(*this);
}

void NetCoopSettings::read(const toml::table& config)
{
    const auto coop = config["net_coop"];
    const bool is720p = coop["resolution"].value<std::string>().value_or("1080p") == "720p";
    NetCoopRelay::instance().setCoopResolution720p(is720p, false);
    if (auto ip = coop["last_host_ip"].value<std::string>())
        NetCoopRelay::instance().setLastHostIp(*ip, false);
}

void NetCoopSettings::write(toml::table& config) const
{
    const auto& relay = NetCoopRelay::instance();
    const bool is720p = relay.coopResolution720p();
    const std::string lastIp = relay.lastHostIp();
    if (!is720p && lastIp.empty())
        return;

    auto& table = settings::SettingsStore::table(config, "net_coop");
    if (is720p)
        table.insert_or_assign("resolution", "720p");
    if (!lastIp.empty())
        table.insert_or_assign("last_host_ip", lastIp);
}

} // namespace akira::play
