#pragma once

#include <expected>
#include <utility>

#include <switch.h>

#include <arpa/inet.h>

#include <libchiaking/platform/platform.hpp>

namespace akira::network {

class NifmSession {
public:
    struct IpConfig {
        libchiaking::platform::IpAddress address;
        libchiaking::platform::IpAddress mask;
        libchiaking::platform::IpAddress gateway;
        libchiaking::platform::IpAddress primaryDns;
        libchiaking::platform::IpAddress secondaryDns;
    };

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

    auto ipConfig() const -> std::expected<IpConfig, Result>
    {
        u32 address = 0;
        u32 mask = 0;
        u32 gateway = 0;
        u32 primary = 0;
        u32 secondary = 0;
        if (const Result read = nifmGetCurrentIpConfigInfo(&address, &mask, &gateway, &primary, &secondary); R_FAILED(read))
            return std::unexpected(read);
        return IpConfig{ .address = addressOf(address),
            .mask = addressOf(mask),
            .gateway = addressOf(gateway),
            .primaryDns = addressOf(primary),
            .secondaryDns = addressOf(secondary) };
    }

private:
    NifmSession() = default;

    static auto addressOf(u32 networkOrder) -> libchiaking::platform::IpAddress
    {
        return libchiaking::platform::IpAddress::from_ipv4_number(ntohl(networkOrder));
    }

    bool held = true;
};

}
