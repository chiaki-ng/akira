#include "accounts/account_settings.hpp"
#include "settings/settings_store.hpp"
#include "log/log.hpp"

#include <algorithm>
#include <utility>

namespace akira::accounts {

AccountSettings::AccountSettings(settings::SettingsStore& store, LegacyGate legacyGate)
    : store(store), legacyGate(std::move(legacyGate)), signInStore(*this, store)
{
    read(store.loaded());
    store.attach(*this);
}

AccountSettings::~AccountSettings()
{
    store.detach(*this);
}

void AccountSettings::read(const toml::table& config)
{
    if (const auto* rows = config["profiles"].as_array()) {
        for (const auto& element : *rows) {
            const auto* row = element.as_table();
            if (!row) continue;

            Profile profile;
            profile.id = (*row)["profile_id"].value<int64_t>().value_or(0);
            if (profile.id <= 0) continue;

            profile.onlineId = (*row)["online_id"].value<std::string>().value_or("");
            if (const auto text = (*row)["account_id"].value<std::string>())
                profile.account = libchiaking::AccountId::from_base64(*text);
            profile.avatarUrl = (*row)["avatar_url"].value<std::string>().value_or("");
            profile.trophiesEnabled = (*row)["trophies_enabled"].value<bool>().value_or(true);
            profile.legacy = (*row)["legacy"].value<bool>().value_or(false);
            if (const auto* ignored = (*row)["ignored_consoles"].as_array()) {
                for (const auto& item : *ignored) {
                    const auto* console = item.as_table();
                    if (!console) continue;
                    const auto hardwareId = libchiaking::consoles::HardwareId::parse(
                        (*console)["hardware_id"].value<std::string>().value_or(""));
                    if (!hardwareId || profile.ignores(*hardwareId)) continue;
                    profile.ignoredConsoles.push_back(
                        IgnoredConsole{ *hardwareId, (*console)["name"].value<std::string>().value_or("") });
                }
            }

            entries.push_back(profile);
            if (profile.id >= nextId)
                nextId = profile.id + 1;
        }
    }

    if (auto val = config["active_profile_id"].value<int64_t>())
        activeId = *val;

    log::info("Loaded {} profile(s) from TOML config", entries.size());
    logProfileCensus("load");
    refreshLegacyGate();
}

void AccountSettings::write(toml::table& config) const
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    toml::array rows;
    for (const Profile& p : entries) {
        toml::table row;
        row.insert("profile_id", p.id);
        if (!p.onlineId.empty()) row.insert("online_id", p.onlineId);
        if (p.account) row.insert("account_id", p.accountText());
        if (!p.avatarUrl.empty()) row.insert("avatar_url", p.avatarUrl);
        if (!p.trophiesEnabled) row.insert("trophies_enabled", false);
        if (p.legacy) row.insert("legacy", true);
        if (!p.ignoredConsoles.empty()) {
            toml::array ignored;
            for (const IgnoredConsole& console : p.ignoredConsoles)
                ignored.push_back(toml::table{ { "hardware_id", console.hardwareId.text() }, { "name", console.name } });
            row.insert("ignored_consoles", std::move(ignored));
        }
        rows.push_back(std::move(row));
    }
    if (!rows.empty())
        config.insert("profiles", std::move(rows));

    if (activeId > 0)
        config.insert("active_profile_id", activeId);
}

auto AccountSettings::profiles() const -> std::vector<Profile>
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    return entries;
}

auto AccountSettings::entry(int64_t id) -> Profile*
{
    const auto found = std::ranges::find(entries, id, &Profile::id);
    return found == entries.end() ? nullptr : &*found;
}

auto AccountSettings::entry(int64_t id) const -> const Profile*
{
    const auto found = std::ranges::find(entries, id, &Profile::id);
    return found == entries.end() ? nullptr : &*found;
}

auto AccountSettings::findProfile(ProfileId id) const -> std::optional<Profile>
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    const Profile* found = entry(id.value());
    return found ? std::optional(*found) : std::nullopt;
}

auto AccountSettings::activeProfile() const -> std::optional<Profile>
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    const Profile* found = entry(activeId);
    return found ? std::optional(*found) : std::nullopt;
}

auto AccountSettings::activeProfileId() const -> int64_t
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    return activeId;
}

auto AccountSettings::ensureActiveEntry() -> Profile&
{
    if (Profile* found = entry(activeId))
        return *found;
    Profile created;
    created.id = nextId++;
    activeId = created.id;
    return entries.emplace_back(std::move(created));
}

void AccountSettings::setActiveProfileId(int64_t id)
{
    {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        if (activeId != id) {
            const Profile* from = entry(activeId);
            const Profile* to = entry(id);
            log::info("Active profile {} ({}) -> {} ({})",
                activeId, from ? from->label() : std::string("<none>"),
                id, to ? to->label() : std::string("<none>"));
        }
        activeId = id;
    }
    refreshLegacyGate();
}

void AccountSettings::logProfileCensus(const char* stage) const
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    log::info("Profile census [{}]: active={} count={}", stage, activeId, entries.size());
    for (const Profile& p : entries) {
        log::info("  profile id={} label='{}' legacy={} account={}",
            p.id, p.label(), p.legacy, p.account.has_value());
    }
}

bool AccountSettings::readProfile(int64_t id, const std::function<void(const Profile&)>& fn) const
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    const Profile* p = entry(id);
    if (!p)
        return false;
    fn(*p);
    return true;
}

bool AccountSettings::updateProfile(int64_t id, const std::function<void(Profile&)>& fn)
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    Profile* p = entry(id);
    if (!p)
        return false;
    fn(*p);
    return true;
}

bool AccountSettings::activeProfileTrophiesEnabled() const
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    const Profile* p = entry(activeId);
    return p ? p->trophiesEnabled : true;
}

void AccountSettings::setActiveProfileTrophiesEnabled(bool enabled)
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if (Profile* p = entry(activeId))
        p->trophiesEnabled = enabled;
}

int64_t AccountSettings::addProfile(const Profile& profile)
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    Profile copy = profile;
    copy.id = nextId++;
    entries.push_back(copy);
    return copy.id;
}

void AccountSettings::ignoreConsole(IgnoredConsole console)
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    Profile* active = entry(activeId);
    if (!active || active->ignores(console.hardwareId))
        return;
    log::info("Profile {} ignores console {} ({})", activeId, console.name, console.hardwareId.text());
    active->ignoredConsoles.push_back(std::move(console));
}

void AccountSettings::restoreConsole(libchiaking::consoles::HardwareId hardwareId)
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    if (Profile* active = entry(activeId)) {
        if (std::erase_if(active->ignoredConsoles, [hardwareId](const IgnoredConsole& console) { return console.hardwareId == hardwareId; }) > 0)
            log::info("Profile {} shows console {} again", activeId, hardwareId.text());
    }
}

std::optional<int64_t> AccountSettings::profileHolding(libchiaking::AccountId account, int64_t except) const
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    const auto found = std::ranges::find_if(entries,
        [&](const Profile& profile) { return profile.id != except && profile.account == account; });
    if (found == entries.end())
        return std::nullopt;
    return found->id;
}

bool AccountSettings::nameTaken(const std::string& name, int64_t except) const
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    return std::ranges::any_of(entries,
        [&](const Profile& profile) { return profile.id != except && profile.onlineId == name; });
}

void AccountSettings::removeProfile(int64_t id)
{
    {
        std::lock_guard<std::recursive_mutex> lock(mutex);
        std::erase_if(entries, [id](const Profile& p) { return p.id == id; });
        if (activeId == id)
            activeId = entries.empty() ? 0 : entries.front().id;
    }
    refreshLegacyGate();
}

bool AccountSettings::isLegacyProfileActive() const
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    const Profile* p = entry(activeId);
    return p && p->legacy;
}

void AccountSettings::refreshLegacyGate() const
{
    if (legacyGate)
        legacyGate(isLegacyProfileActive());
}

std::string AccountSettings::psnOnlineId() const
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    const Profile* p = entry(activeId);
    return p ? p->onlineId : "";
}

void AccountSettings::setPsnOnlineId(const std::string& id)
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    ensureActiveEntry().onlineId = id;
}

std::optional<libchiaking::AccountId> AccountSettings::psnAccountId() const
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    const Profile* p = entry(activeId);
    return p ? p->account : std::nullopt;
}

void AccountSettings::setPsnAccountId(std::optional<libchiaking::AccountId> account)
{
    std::lock_guard<std::recursive_mutex> lock(mutex);
    ensureActiveEntry().account = account;
}

}
