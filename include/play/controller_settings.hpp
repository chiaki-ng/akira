#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "play/remap_target.hpp"
#include "play/rumble_profile.hpp"
#include "play/swipe_direction.hpp"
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

using ButtonMapping = std::map<uint32_t, std::vector<uint64_t>>;

class ControllerSettings final : public settings::Section {
public:
    explicit ControllerSettings(settings::SettingsStore& store);
    ~ControllerSettings() override;

    ControllerSettings(const ControllerSettings&) = delete;
    ControllerSettings& operator=(const ControllerSettings&) = delete;

    void write(toml::table& config) const override;

    HapticPreset hapticPreset() const { return haptic; }

    GyroSource gyroSource() const { return gyro; }
    void setGyroSource(GyroSource source) { gyro = source; }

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
    bool isButtonEnabled(uint32_t chiakiButton) const;

private:
    static RumbleProfile defaultRumbleProfile(const std::string& key);
    static RumbleSource sourceFromLegacyPreset(HapticPreset preset);
    static RumbleProfile legacySwitchProfile(const toml::table* rumble);
    static std::string hidButtonName(uint64_t button);
    static uint64_t hidButtonOf(const std::string& name);
    static std::string chiakiButtonKey(uint32_t button);
    static uint32_t chiakiButtonOf(const std::string& key);
    static constexpr std::array<std::pair<std::string_view, uint32_t>, 18> remapKeys{{
        {"cross", remapKey(RemapTarget::Cross)},
        {"circle", remapKey(RemapTarget::Moon)},
        {"square", remapKey(RemapTarget::Box)},
        {"triangle", remapKey(RemapTarget::Pyramid)},
        {"l1", remapKey(RemapTarget::L1)},
        {"r1", remapKey(RemapTarget::R1)},
        {"l2", remapKey(RemapTarget::L2)},
        {"r2", remapKey(RemapTarget::R2)},
        {"l3", remapKey(RemapTarget::L3)},
        {"r3", remapKey(RemapTarget::R3)},
        {"options", remapKey(RemapTarget::Options)},
        {"share", remapKey(RemapTarget::Share)},
        {"touchpad", remapKey(RemapTarget::Touchpad)},
        {"ps", remapKey(RemapTarget::Ps)},
        {"swipe_up", SWIPE_TOUCHPAD_UP},
        {"swipe_down", SWIPE_TOUCHPAD_DOWN},
        {"swipe_left", SWIPE_TOUCHPAD_LEFT},
        {"swipe_right", SWIPE_TOUCHPAD_RIGHT},
    }};

    void read(const toml::table& config);
    void readRumble(const toml::table& rumble);
    void readButtonMapping(const toml::table& table);

    settings::SettingsStore& store;

    HapticPreset haptic = HapticPreset::Disabled;
    GyroSource gyro = GyroSource::Auto;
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
