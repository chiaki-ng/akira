#include "platform/stats/nxext/provider.hpp"

#include "settings/developer_settings.hpp"
#include "platform/stats/nxext/ipc_service.hpp"

#include <utility>

namespace akira::platform::nxext
{

NxextStatsProvider::NxextStatsProvider(const settings::DeveloperSettings& developer,
    const network::WireGuardManager& wireGuard)
    : m_developer(developer)
    , m_wire_guard(wireGuard)
{
}

NxextStatsProvider::~NxextStatsProvider() = default;

void NxextStatsProvider::streamStarted(play::Session& session)
{
    if (!m_developer.ipcStatsEnabled())
        return;
    if (!m_ipc_service)
    {
        auto service = std::make_unique<IpcStatsService>(m_wire_guard);
        if (!service->Start())
            return;
        m_ipc_service = std::move(service);
    }
    m_ipc_service->Attach(session);
}

void NxextStatsProvider::streamStopped()
{
    if (m_ipc_service)
        m_ipc_service->Detach();
}

}
