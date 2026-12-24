#ifndef AKIRA_HOST_HPP
#define AKIRA_HOST_HPP

#include <array>
#include <atomic>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <libchiaking/consoles.hpp>

#include "app/ui_dispatcher.hpp"
#include "consoles/console_facts.hpp"
#include "consoles/host_record.hpp"
#include "consoles/host_type.hpp"
#include "registration.hpp"

namespace akira::accounts {
class AccountSettings;
}

namespace akira::app {
class AppSettings;
}

namespace akira::network {
class WireGuardManager;
}

namespace akira::play {
class ChiakiCore;
}

namespace akira::consoles {

// Registration error codes
enum class RegisterRefusal { accountId, onlineId, consoleType, holepunch, invalidPin, noThread };

using RegisterStart = std::expected<void, RegisterRefusal>;

class Host {
    friend class HostCatalog;
    friend class DiscoveryManager;

public:
    using Firmware = libchiaking::consoles::Firmware;
    using HardwareId = libchiaking::consoles::HardwareId;
    using Presence = libchiaking::consoles::Presence;
    using WakeRefusal = libchiaking::consoles::WakeRefusal;

    enum class PairingOutcome : uint8_t {
        Paired,
        Refused,
        WrongPin,
        UnknownAccount,
        Failed,
        Canceled
    };

    enum class AddressRefusal : uint8_t {
        Invalid,
        NotSaved
    };

    using PairingCallback = std::function<void(PairingOutcome)>;
    using PairingStageCallback = std::function<void(int index, int total)>;

private:
    class InternetPairingWatcher final : public libchiaking::consoles::PairingWatcher {
    public:
        InternetPairingWatcher(app::UiDispatcher& dispatcher, std::weak_ptr<std::atomic<uint64_t>> alive,
                               uint64_t generation, PairingStageCallback stage);
        void on_stage(libchiaking::consoles::InternetPairingStage stage) override;

    private:
        app::UiDispatcher& dispatcher;
        std::weak_ptr<std::atomic<uint64_t>> alive;
        uint64_t generation;
        PairingStageCallback stage;
    };

    static constexpr int internetPairingStages = 4;

    const accounts::AccountSettings& accountSettings;
    const app::AppSettings& appSettings;
    app::UiDispatcher& dispatcher;
    play::ChiakiCore& core;

    int haptic = -1;  // -1=inherit from global, 0=disabled, 1=weak, 2=strong

    std::optional<libchiaking::AccessCode> consolePIN;  // 4-digit login PIN for auto-login (optional)

    std::optional<std::uint32_t> pinnedTakionVersion;
    std::optional<libchiaking::media::VideoCodec> codec;

    // Host identification
    std::string hostName;
    std::optional<HardwareId> hardwareId;
    std::string hostAddr;
    std::string serverNickname;

    // Remote connection info
    RemoteDuid remoteDuid;  // DUID for matching remote hosts

    // Target console type
    std::optional<Firmware> firmware;
    Presence presence = Presence::unknown;

    int64_t consoleId = 0;
    std::vector<Registration> legacyRegistrations;
    std::vector<int64_t> manualProfiles;
    std::shared_ptr<libchiaking::consoles::Console> console;

    bool discovered = false;
    bool psnRemotePlayDisabled = false;
    bool needsLinking = false;
    bool inConfig = false;
    HostType hostType = HostType::Discovered;


    std::shared_ptr<std::atomic<uint64_t>> pairingGeneration = std::make_shared<std::atomic<uint64_t>>(0);
    libchiaking::platform::Thread pairingThread;

    void finishPairing(PairingOutcome outcome, std::shared_ptr<libchiaking::consoles::Console> paired,
                       const PairingCallback& done);
    static PairingOutcome outcomeOf(const libchiaking::consoles::PairingFailure& failure);
    static constexpr uint32_t unknownAccountReason = 0x80108b02U;
    static constexpr uint32_t wrongPinReason = 0x80108b09U;
    static void postStage(app::UiDispatcher& dispatcher, const std::weak_ptr<std::atomic<uint64_t>>& alive,
                          uint64_t generation, const PairingStageCallback& stage, int index);

public:
    Host(HostRecord record, const accounts::AccountSettings& accounts, const app::AppSettings& app,
         app::UiDispatcher& dispatcher, play::ChiakiCore& core);
    ~Host();

    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;

    HostRecord record() const;
    ConsoleFacts facts() const;

    // Host info getters
    std::string getHostName() const { return hostName; }
    std::string getHostAddr() const;
    std::string getHostId() const { return hardwareId ? hardwareId->text() : std::string{}; }
    std::optional<HardwareId> getHardwareId() const { return hardwareId; }
    std::optional<Firmware> getFirmware() const;
    Presence getPresence() const { return presence; }
    const std::shared_ptr<libchiaking::consoles::Console>& getConsole() const { return console; }

    // Host info setters
    void setHostAddr(const std::string& addr) { hostAddr = addr; }
    void setFirmware(std::optional<Firmware> value) { firmware = value; }
    void setPresence(Presence value) { presence = value; }
    void linkConsole(std::shared_ptr<libchiaking::consoles::Console> linked);
    [[nodiscard]] std::expected<void, AddressRefusal> moveTo(const std::string& address);

    std::span<const std::uint32_t> pinnableTakionVersions() const;
    bool isPinnableTakionVersion(std::uint32_t version) const;
    std::optional<std::uint32_t> getPinnedTakionVersion() const { return pinnedTakionVersion; }
    void pinTakionVersion(std::optional<std::uint32_t> version) { pinnedTakionVersion = version; }
    std::optional<libchiaking::media::VideoCodec> getCodec() const { return codec; }
    void chooseCodec(std::optional<libchiaking::media::VideoCodec> chosen) { codec = chosen; }

    // Status checks
    bool isDiscovered() const { return discovered; }
    void setDiscovered(bool value) { discovered = value; }
    bool isRegistered() const { return hasRpKey(); }
    bool hasRpKey() const;
    bool isReady() const { return presence == Presence::ready; }
    bool isPS5() const;
    bool needsAccountId() const;
    bool isPsnRemotePlayDisabled() const { return psnRemotePlayDisabled; }
    void setPsnRemotePlayDisabled(bool v) { psnRemotePlayDisabled = v; }
    bool isRemote() const { return hostType == HostType::Remote; }
    bool usesInternetPairing() const { return isRemote() && !isPS5(); }
    bool isManual() const { return hostType == HostType::Manual; }
    bool isAuto() const { return hostType == HostType::Auto; }
    HostType getHostType() const { return hostType; }
    void setHostType(HostType type) { hostType = type; }
    bool needsLink() const { return needsLinking; }
    void setNeedsLink(bool value) { needsLinking = value; }
    bool isInConfig() const { return inConfig; }
    void setInConfig(bool value) { inConfig = value; }

    // Console state helpers
    bool isStandby() const { return presence == Presence::rest_mode; }
    bool isAwake() const { return presence == Presence::ready; }

    // Console PIN for auto-login
    auto consolePin() const -> std::optional<libchiaking::AccessCode>
    {
        return consolePIN ? std::optional(consolePIN->clone()) : std::nullopt;
    }
    void setConsolePin(std::optional<libchiaking::AccessCode> pin) { consolePIN = std::move(pin); }

    // Remote DUID for matching remote hosts
    std::optional<libchiaking::consoles::DeviceUid> getRemoteDuid() const { return remoteDuid.uid(); }
    void setRemoteDuid(libchiaking::consoles::DeviceUid duid) { remoteDuid = RemoteDuid(duid); }
    void copyRemoteDuidFrom(const Host& other) { remoteDuid = other.remoteDuid; }

    // Per-host haptic setting (-1=inherit, 0=disabled, 1=weak, 2=strong)
    int getHapticRaw() const { return haptic; }
    void setHapticRaw(int value) { haptic = value; }

    // Get display-friendly state string
    std::string getStateString() const;
    std::string getTargetString() const;

    [[nodiscard]] libchiaking::Expected<void, WakeRefusal> wake(network::WireGuardManager& wireGuard);
    libchiaking::consoles::HomeNetwork homeNetwork(network::WireGuardManager& wireGuard) const;
    [[nodiscard]] auto registerHost(libchiaking::consoles::PairingPin pin, PairingCallback done) -> RegisterStart;
    [[nodiscard]] auto registerOverInternet(PairingStageCallback stage, PairingCallback done) -> RegisterStart;
    bool canPairOverInternet() const;
    void cancelRegistration();
    void abandonRegistration();
    void releaseConsole();

    void copyRegistrationFrom(const Host* other);
    bool hasLegacyRegistration(int64_t profileId) const;
    void removeRegistrationsForProfile(int64_t profileId);
    void addManualProfile(int64_t profileId);
    void dropManualProfile(int64_t profileId);
    bool addedElsewhere(int64_t profileId) const;
    int64_t getConsoleId() const { return consoleId; }
};

}

#endif // AKIRA_HOST_HPP
