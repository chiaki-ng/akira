#include "play/chiaki_core.hpp"
#include "log/log.hpp"
#include "accounts/account_settings.hpp"
#include "consoles/console_settings.hpp"
#include "settings/developer_settings.hpp"
#include "settings/settings_store.hpp"
#include "app/boot_trace.hpp"

#include <switch.h>

#include <chrono>
#include <cstdint>

namespace akira::play {

namespace platform = libchiaking::platform;

auto ChiakiCore::threadPlacement() noexcept -> platform::horizon::ThreadPlacementPolicy
{
    platform::horizon::ThreadPlacementPolicy policy;
    const auto base = policy.placement(platform::ThreadRole::unspecified);
    if (const auto background = platform::horizon::ThreadPlacement::make(
            base.core(), static_cast<std::uint8_t>(base.priority() + 1), base.stack_size()))
        policy.place(platform::ThreadRole::unspecified, *background);
    const auto session = policy.placement(platform::ThreadRole::session);
    if (const auto audio = platform::horizon::ThreadPlacement::make(session.core(), audioPriority, session.stack_size()))
        policy.place(platform::ThreadRole::audio, *audio);
    if constexpr (AKIRA_PLATFORM_OUNCE) {
        const auto link = policy.placement(platform::ThreadRole::transport);
        if (const auto transport = platform::horizon::ThreadPlacement::make(3, link.priority(), link.stack_size()))
            policy.place(platform::ThreadRole::transport, *transport);
    }
    return policy;
}

void ChiakiCore::placeCurrentThread(platform::ThreadRole role) noexcept
{
    const auto placement = threadPlacement().placement(role);
    if (R_FAILED(svcSetThreadCoreMask(CUR_THREAD_HANDLE, placement.core(), 1u << placement.core())))
        log::warning("[CORE] could not move a thread to core {}", static_cast<unsigned>(placement.core()));
    if (R_FAILED(svcSetThreadPriority(CUR_THREAD_HANDLE, placement.priority())))
        log::warning("[CORE] could not give a thread priority 0x{:x}", static_cast<unsigned>(placement.priority()));
}

ChiakiCore::ChiakiCore(Settings settings, app::UiDispatcher& dispatcher, std::function<void()> signInRenewed)
    : settings(settings),
      dispatcher(dispatcher),
      signInRenewed(std::move(signInRenewed)),
      threadingProvider((app::BootTrace::stage("core threading"), threadPlacement())),
      httpProvider((app::BootTrace::stage("core http"), transportSettings()), threadingProvider, steadyClock, &coreLog),
      webSocketProvider((app::BootTrace::stage("core websocket"), threadingProvider), steadyClock),
      gatewayProvider((app::BootTrace::stage("core gateway"), platform::make_gateway_provider(threadingProvider, steadyClock))),
      factory((app::BootTrace::stage("core factory"), platform::PlatformProviders{
          .threading = &threadingProvider,
          .clock = &steadyClock,
          .wall_clock = &systemClock,
          .random = &secureRandom,
          .crypto = &cryptoProvider,
          .http = &gatedHttp,
          .websocket = &gatedWebSocket,
          .diagnostics = &coreLog,
          .gateway = gatewayProvider.get(),
          .secure_datagram = &secureDatagrams,
      })),
      recordStore((app::BootTrace::stage("core records"), recordRoot)),
      chiakiNg((app::BootTrace::stage("core open"), libchiaking::ChiakiNg::open(
          factory, libchiaking::ChiakiNg::Stores{settings.accounts.signIns(), settings.consoles.pairings(), datacenters, &devices,
                                                 recordStore})))
{
    app::BootTrace::stage("core ready");
    settings.developer.setCoreLog(&coreLog);
    app::BootTrace::stage("core remember saved");
    rememberSaved();
}

ChiakiCore::~ChiakiCore()
{
    settings.developer.setCoreLog(nullptr);
}

auto ChiakiCore::missing() const noexcept -> std::optional<Missing>
{
    if (chiakiNg)
        return std::nullopt;
    return chiakiNg.error();
}

auto ChiakiCore::chiaki() -> libchiaking::ChiakiNg&
{
    return chiakiNg.value();
}

auto ChiakiCore::transportSettings() noexcept -> platform::HttpTransportSettings
{
    return platform::HttpTransportSettings{
        .transport = platform::HttpTransport::multi,
        .multi = {.max_host_connections = 2, .max_total_connections = 6, .dns_cache_lifetime = std::chrono::seconds{0}},
        .pool = {.idle_handles = 2, .connections_per_handle = 1},
        .tls_handshake_blocks = true,
    };
}

void ChiakiCore::rememberSaved()
{
    if (!chiakiNg) {
        log::error("[CORE] ChiakiNg did not open: {} provider missing",
            chiakiNg.error() == Missing::crypto ? "crypto" : "http");
        return;
    }

    if (auto returned = chiakiNg->users().welcome_back())
        log::info("[CORE] remembered {} user(s), skipped {}", returned->users.size(), returned->rejected);
    else
        log::error("[CORE] saved users could not be read");

    if (auto remembered = chiakiNg->consoles().remember_saved())
        log::info("[CORE] remembered {} console(s), skipped {}", remembered->consoles.size(),
            remembered->rejected);
    else
        log::error("[CORE] saved consoles could not be read");

    psnAccounts.emplace(*chiakiNg, settings.accounts, threadingProvider, steadyClock, random(), dispatcher);
    if (signInRenewed)
        psnAccounts->setRenewedObserver(signInRenewed);
}

auto ChiakiCore::UnkeptDatacenters::load(libchiaking::catalog::ServiceGeneration)
    -> libchiaking::Expected<std::vector<libchiaking::play::DatacenterMeasurement>, Error>
{
    return std::vector<libchiaking::play::DatacenterMeasurement>{};
}

auto ChiakiCore::UnkeptDatacenters::save(libchiaking::catalog::ServiceGeneration,
    std::span<const libchiaking::play::DatacenterMeasurement>) -> libchiaking::Expected<void, Error>
{
    return {};
}

auto ChiakiCore::UnkeptDevices::load_identity()
    -> libchiaking::Expected<std::optional<libchiaking::kakusan::SavedIdentity>, Error>
{
    return std::optional<libchiaking::kakusan::SavedIdentity>{};
}

auto ChiakiCore::UnkeptDevices::save_identity(const libchiaking::kakusan::SavedIdentity&) -> libchiaking::Expected<void, Error>
{
    return {};
}

auto ChiakiCore::UnkeptDevices::load_devices()
    -> libchiaking::Expected<std::vector<libchiaking::kakusan::SavedDevice>, Error>
{
    return std::vector<libchiaking::kakusan::SavedDevice>{};
}

auto ChiakiCore::UnkeptDevices::save(const libchiaking::kakusan::SavedDevice&) -> libchiaking::Expected<void, Error>
{
    return {};
}

auto ChiakiCore::UnkeptDevices::remove(const libchiaking::kakusan::IdentityKey&) -> libchiaking::Expected<void, Error>
{
    return {};
}

}
