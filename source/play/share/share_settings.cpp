#include "play/share/share_settings.hpp"

#include "settings/settings_store.hpp"

namespace akira::play::share {

ShareSettings::ShareSettings(settings::SettingsStore& store)
    : store(store)
    , host(store.loaded()["share"]["last_host"].value_or(std::string()))
{
    store.attach(*this);
}

ShareSettings::~ShareSettings()
{
    store.detach(*this);
}

void ShareSettings::write(toml::table& config) const
{
    if (!host.empty())
        settings::SettingsStore::table(config, "share").insert_or_assign("last_host", host);
}

}
