#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "accounts/profile.hpp"
#include "accounts/profile_id.hpp"
#include "accounts/sign_in_store.hpp"
#include "settings/section.hpp"

namespace akira::settings {
class SettingsStore;
}

namespace akira::accounts {

class AccountSettings final : public settings::Section {
public:
    using LegacyGate = std::function<void(bool)>;

    AccountSettings(settings::SettingsStore& store, LegacyGate legacyGate);
    ~AccountSettings() override;

    AccountSettings(const AccountSettings&) = delete;
    AccountSettings& operator=(const AccountSettings&) = delete;

    void write(toml::table& config) const override;

    auto profiles() const -> std::vector<Profile>;
    auto findProfile(ProfileId id) const -> std::optional<Profile>;
    auto activeProfile() const -> std::optional<Profile>;
    auto activeProfileId() const -> int64_t;
    void setActiveProfileId(int64_t id);
    void logProfileCensus(const char* stage) const;
    bool readProfile(int64_t id, const std::function<void(const Profile&)>& fn) const;
    bool updateProfile(int64_t id, const std::function<void(Profile&)>& fn);
    bool activeProfileTrophiesEnabled() const;
    void setActiveProfileTrophiesEnabled(bool enabled);
    int64_t addProfile(const Profile& profile);
    void removeProfile(int64_t id);
    std::optional<int64_t> profileHolding(libchiaking::AccountId account, int64_t except) const;
    bool nameTaken(const std::string& name, int64_t except) const;
    void ignoreConsole(IgnoredConsole console);
    void restoreConsole(libchiaking::consoles::HardwareId hardwareId);

    /*
     * Legacy is a property of the active profile, not of the install: a household can
     * hold one of each. Everything PSN already reads through getActiveProfile(), so this
     * is the grain the rest of the code already has.
     */
    bool isLegacyProfileActive() const;

    /*
     * Mirrors isLegacyProfileActive() into the HTTP layer. Must be called after anything
     * that changes which profile is active or what credentials it holds - not only on a
     * profile switch - or the gate goes stale in either direction.
     */
    void refreshLegacyGate() const;

    std::string psnOnlineId() const;
    void setPsnOnlineId(const std::string& id);
    std::optional<libchiaking::AccountId> psnAccountId() const;
    void setPsnAccountId(std::optional<libchiaking::AccountId> account);

    SignInStore& signIns() { return signInStore; }

private:
    void read(const toml::table& config);
    auto entry(int64_t id) -> Profile*;
    auto entry(int64_t id) const -> const Profile*;
    auto ensureActiveEntry() -> Profile&;

    settings::SettingsStore& store;
    LegacyGate legacyGate;
    std::vector<Profile> entries;
    int64_t activeId = 0;
    int64_t nextId = 1;
    mutable std::recursive_mutex mutex;
    SignInStore signInStore;
};

}
