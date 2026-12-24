#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include <libchiaking/catalog_types.hpp>
#include <libchiaking/chiaki_ng.hpp>
#include <libchiaking/kakusan.hpp>
#include <libchiaking/play_types.hpp>
#include <libchiaking/platform/stock_providers.hpp>
#include <libchiaking/platform/defaults.hpp>

#include "network/gated_http_provider.hpp"
#include "network/gated_web_socket_provider.hpp"
#include "log/core_log.hpp"
#include "accounts/accounts.hpp"
#include "app/ui_dispatcher.hpp"

namespace akira::consoles {
class ConsoleSettings;
}

namespace akira::settings {
class DeveloperSettings;
class SettingsStore;
}

namespace akira::play {

class ChiakiCore {
public:
    using Missing = libchiaking::ChiakiNg::Missing;

    static constexpr const char* recordRoot = "sdmc:/switch/akira";

    struct Settings {
        settings::SettingsStore& store;
        settings::DeveloperSettings& developer;
        accounts::AccountSettings& accounts;
        consoles::ConsoleSettings& consoles;
    };

    ChiakiCore(Settings settings, app::UiDispatcher& dispatcher, std::function<void()> signInRenewed);
    ~ChiakiCore();

    ChiakiCore(const ChiakiCore&) = delete;
    ChiakiCore& operator=(const ChiakiCore&) = delete;

    auto threading() noexcept -> libchiaking::platform::ThreadingProvider& { return threadingProvider; }
    auto clock() noexcept -> libchiaking::platform::ClockProvider& { return factory.clock(); }
    auto wallClock() noexcept -> libchiaking::platform::ClockProvider& { return factory.wall_clock(); }
    auto random() noexcept -> libchiaking::platform::SecureRandomProvider& { return factory.random(); }
    auto crypto() noexcept -> libchiaking::platform::CryptoProvider& { return cryptoProvider; }
    auto network() noexcept -> libchiaking::platform::NetworkProvider& { return factory.network(); }
    auto http() noexcept -> libchiaking::platform::SelectedCurlHttpProvider& { return httpProvider; }
    auto gateway() noexcept -> libchiaking::platform::GatewayProvider* { return gatewayProvider.get(); }
    auto log() noexcept -> log::CoreLog& { return coreLog; }
    auto records() noexcept -> libchiaking::platform::RecordStore& { return recordStore; }

    static void placeCurrentThread(libchiaking::platform::ThreadRole role) noexcept;

    auto opened() const noexcept -> bool { return chiakiNg.has_value(); }
    auto missing() const noexcept -> std::optional<Missing>;
    auto chiaki() -> libchiaking::ChiakiNg&;
    auto accounts() noexcept -> accounts::Accounts* { return psnAccounts ? &*psnAccounts : nullptr; }

private:
    class UnkeptDatacenters final : public libchiaking::play::DatacenterStore {
    public:
        auto load(libchiaking::catalog::ServiceGeneration service)
            -> libchiaking::Expected<std::vector<libchiaking::play::DatacenterMeasurement>, Error> override;
        auto save(libchiaking::catalog::ServiceGeneration service,
            std::span<const libchiaking::play::DatacenterMeasurement> measurements)
            -> libchiaking::Expected<void, Error> override;
    };

    class UnkeptDevices final : public libchiaking::kakusan::DeviceStore {
    public:
        auto load_identity() -> libchiaking::Expected<std::optional<libchiaking::kakusan::SavedIdentity>, Error> override;
        auto save_identity(const libchiaking::kakusan::SavedIdentity& identity) -> libchiaking::Expected<void, Error> override;
        auto load_devices() -> libchiaking::Expected<std::vector<libchiaking::kakusan::SavedDevice>, Error> override;
        auto save(const libchiaking::kakusan::SavedDevice& device) -> libchiaking::Expected<void, Error> override;
        auto remove(const libchiaking::kakusan::IdentityKey& key) -> libchiaking::Expected<void, Error> override;
    };

    static auto transportSettings() noexcept -> libchiaking::platform::HttpTransportSettings;
    static constexpr std::uint8_t audioPriority = 0x2A;

    static auto threadPlacement() noexcept -> libchiaking::platform::horizon::ThreadPlacementPolicy;

    void rememberSaved();

    Settings settings;
    app::UiDispatcher& dispatcher;
    std::function<void()> signInRenewed;
    libchiaking::platform::horizon::ThreadingProvider threadingProvider;
    libchiaking::platform::SteadyClock steadyClock;
    libchiaking::platform::SystemClock systemClock;
    log::CoreLog coreLog;
    libchiaking::platform::SelectedCurlHttpProvider httpProvider;
    libchiaking::platform::CurlWebSocketProvider webSocketProvider;
    network::GatedHttpProvider gatedHttp{httpProvider};
    network::GatedWebSocketProvider gatedWebSocket{webSocketProvider};
    libchiaking::platform::SystemSecureRandom secureRandom;
    libchiaking::platform::libnx::LibnxCryptoProvider cryptoProvider{secureRandom};
    std::unique_ptr<libchiaking::platform::GatewayProvider> gatewayProvider;
    libchiaking::platform::mbedtls::MbedTlsSecureDatagramProvider secureDatagrams;
    libchiaking::platform::DefaultPlatformFactory factory;
    libchiaking::platform::DefaultStorageProvider recordStore;
    UnkeptDatacenters datacenters;
    UnkeptDevices devices;
    libchiaking::Expected<libchiaking::ChiakiNg, Missing> chiakiNg;
    std::optional<accounts::Accounts> psnAccounts;
};

}
