#pragma once

#include <expected>
#include <utility>

#include <curl/curl.h>

namespace akira::app {

class CurlGlobal {
public:
    static auto start() -> std::expected<CurlGlobal, CURLcode>
    {
        if (const CURLcode started = curl_global_init(CURL_GLOBAL_DEFAULT); started != CURLE_OK)
            return std::unexpected(started);
        return CurlGlobal();
    }

    CurlGlobal(CurlGlobal&& other) noexcept
        : held(std::exchange(other.held, false))
    {
    }

    CurlGlobal& operator=(CurlGlobal&&) = delete;
    CurlGlobal(const CurlGlobal&) = delete;
    CurlGlobal& operator=(const CurlGlobal&) = delete;

    ~CurlGlobal()
    {
        if (held)
            curl_global_cleanup();
    }

private:
    CurlGlobal() noexcept = default;

    bool held = true;
};

}
