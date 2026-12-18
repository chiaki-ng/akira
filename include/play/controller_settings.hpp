#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "play/remap_target.hpp"
#include "play/rumble_profile.hpp"
#include "settings/section.hpp"

namespace akira::settings {
class SettingsStore;
}

namespace akira::play {

enum class HapticPreset {
    Disabled = 0,
    Weak = 1,
    Strong = 2,

    ConsoleRumble = 3
};

enum class GyroSource {
    Auto = 0,
    Left = 1,
    Right = 2
};

using ButtonMapping = std::map<RemapTarget, std::vector<uint64_t>>;

class ControllerSettings final : public settings::Section {
public:
    explicit ControllerSettings(settings::SettingsStore& store);
    ~ControllerSettings() override;

    ControllerSettings(const ControllerSettings&) = delete;
    ControllerSettings& operator=(const ControllerSettings&) = delete;

    void write(toml::table& config) const override;

    HapticPreset hapticPreset() const { return haptic; }

    GyroSource gyroSource() const { return gyro.load(); }
    void setGyroSource(GyroSource source) { gyro.store(source); }

    RumbleProfile rumbleProfile(const std::string& key) const;
    void setRumbleProfile(const std::string& key, const RumbleProfile& profile);
    bool hasRumbleProfile(const std::string& key) const;
    bool seedRumbleProfile(const std::string& key, const RumbleProfile* inheritFrom = nullptr);
    void resetRumbleProfile(const std::string& key);

    auto buttonMapping() const -> std::shared_ptr<const ButtonMapping>;
    void setButtonMapping(ButtonMapping value);
    static ButtonMapping defaultButtonMapping();

    bool touchpadEnabled() const { return touchpad; }
    bool swipeUpEnabled() const { return swipeUp; }
    bool swipeDownEnabled() const { return swipeDown; }
    bool swipeLeftEnabled() const { return swipeLeft; }
    bool swipeRightEnabled() const { return swipeRight; }
    void setTouchpadEnabled(bool enabled) { touchpad = enabled; }
    void setSwipeUpEnabled(bool enabled) { swipeUp = enabled; }
    void setSwipeDownEnabled(bool enabled) { swipeDown = enabled; }
    void setSwipeLeftEnabled(bool enabled) { swipeLeft = enabled; }
    void setSwipeRightEnabled(bool enabled) { swipeRight = enabled; }
    bool isButtonEnabled(RemapTarget target) const;

private:
    static RumbleProfile defaultRumbleProfile(const std::string& key);
    static RumbleSource sourceFromLegacyPreset(HapticPreset preset);
    static RumbleProfile legacySwitchProfile(const toml::table* rumble);
    static std::string hidButtonName(uint64_t button);
    static uint64_t hidButtonOf(const std::string& name);
    static std::string targetKey(RemapTarget target);
    static std::optional<RemapTarget> targetNamed(const std::string& key);
    static constexpr std::array<std::pair<std::string_view, RemapTarget>, 18> remapKeys{{
        {"cross", RemapTarget::Cross},
        {"circle", RemapTarget::Moon},
        {"square", RemapTarget::Box},
        {"triangle", RemapTarget::Pyramid},
        {"l1", RemapTarget::L1},
        {"r1", RemapTarget::R1},
        {"l2", RemapTarget::L2},
        {"r2", RemapTarget::R2},
        {"l3", RemapTarget::L3},
        {"r3", RemapTarget::R3},
        {"options", RemapTarget::Options},
        {"share", RemapTarget::Share},
        {"touchpad", RemapTarget::Touchpad},
        {"ps", RemapTarget::Ps},
        {"swipe_up", RemapTarget::SwipeUp},
        {"swipe_down", RemapTarget::SwipeDown},
        {"swipe_left", RemapTarget::SwipeLeft},
        {"swipe_right", RemapTarget::SwipeRight},
    }};

    void read(const toml::table& config);
    void readRumble(const toml::table& rumble);
    void readButtonMapping(const toml::table& table);

    settings::SettingsStore& store;

    HapticPreset haptic = HapticPreset::Disabled;
    std::atomic<GyroSource> gyro{ GyroSource::Auto };
    std::map<std::string, RumbleProfile> rumbleProfiles;
    mutable std::mutex mappingMutex;
    std::shared_ptr<const ButtonMapping> mapping = std::make_shared<const ButtonMapping>(defaultButtonMapping());
    std::atomic<bool> touchpad{ true };
    std::atomic<bool> swipeUp{ true };
    std::atomic<bool> swipeDown{ true };
    std::atomic<bool> swipeLeft{ true };
    std::atomic<bool> swipeRight{ true };
};

}
