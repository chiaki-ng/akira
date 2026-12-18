#pragma once

#include <switch.h>
#include <atomic>
#include <expected>
#include <mutex>
#include "platform/stats/nxext/nxext_ipc_server.h"

namespace akira::network {
class WireGuardManager;
}

namespace akira::play {
class Session;
}

namespace akira::platform::nxext
{

class IpcStatsService
{
public:
    explicit IpcStatsService(const network::WireGuardManager& wireGuard);
    ~IpcStatsService();

    [[nodiscard]] std::expected<void, Result> Start();
    void Stop();
    bool IsRunning() const { return m_running; }
    void Attach(play::Session& session);
    void Detach();

private:
    static void ProcessThreadFunc(void* arg);
    static Result ServiceHandler(void* userdata, const IpcServerRequest* r, u8* out_data, size_t* out_dataSize);

    std::mutex m_session_mutex;
    play::Session* m_session = nullptr;
    const network::WireGuardManager& m_wire_guard;
    IpcServer m_server;
    Thread m_thread;
    std::atomic<bool> m_running{false};
};

}

