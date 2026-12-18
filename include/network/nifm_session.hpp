#pragma once

#include <expected>
#include <utility>

#include <switch.h>

namespace akira::network {

class NifmSession {
public:
    static auto open() -> std::expected<NifmSession, Result>
    {
        const Result opened = nifmInitialize(NifmServiceType_User);
        if (R_FAILED(opened))
            return std::unexpected(opened);
        return NifmSession();
    }

    NifmSession(NifmSession&& other) noexcept
        : held(std::exchange(other.held, false))
    {
    }

    NifmSession& operator=(NifmSession&&) = delete;
    NifmSession(const NifmSession&) = delete;
    NifmSession& operator=(const NifmSession&) = delete;

    ~NifmSession()
    {
        if (held)
            nifmExit();
    }

private:
    NifmSession() = default;

    bool held = true;
};

}
