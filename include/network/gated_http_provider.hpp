#pragma once

#include <libchiaking/platform/platform.hpp>

namespace akira::network {

class GatedHttpProvider final : public libchiaking::platform::HttpProvider {
public:
    explicit GatedHttpProvider(libchiaking::platform::HttpProvider& inner);

    auto perform(const libchiaking::platform::HttpRequest& request, const libchiaking::platform::StopToken& stop)
        -> libchiaking::Expected<libchiaking::platform::HttpResponse, libchiaking::platform::HttpError> override;
    auto start(const libchiaking::platform::HttpRequest& request, const libchiaking::platform::StopToken& stop)
        -> libchiaking::platform::PendingHttpResponse override;

private:
    class Refused final : public libchiaking::platform::PendingHttpResponse::Source {
    public:
        auto wait() -> libchiaking::Expected<libchiaking::platform::HttpResponse, libchiaking::platform::HttpError> override;
    };

    static bool refuses(const libchiaking::platform::HttpRequest& request);

    libchiaking::platform::HttpProvider& inner;
};

}
