#include "network/gated_http_provider.hpp"

#include <memory>

#include "log/log.hpp"
#include "network/sony_gate.hpp"

namespace akira::network {

namespace platform = libchiaking::platform;

GatedHttpProvider::GatedHttpProvider(platform::HttpProvider& inner)
    : inner(inner)
{
}

auto GatedHttpProvider::perform(const platform::HttpRequest& request, const platform::StopToken& stop)
    -> libchiaking::Expected<platform::HttpResponse, platform::HttpError>
{
    if (refuses(request))
        return libchiaking::unexpected(platform::HttpError::unsupported);
    return inner.perform(request, stop);
}

auto GatedHttpProvider::start(const platform::HttpRequest& request, const platform::StopToken& stop)
    -> platform::PendingHttpResponse
{
    if (refuses(request))
        return platform::PendingHttpResponse(std::make_unique<Refused>());
    return inner.start(request, stop);
}

auto GatedHttpProvider::Refused::wait() -> libchiaking::Expected<platform::HttpResponse, platform::HttpError>
{
    return libchiaking::unexpected(platform::HttpError::unsupported);
}

bool GatedHttpProvider::refuses(const platform::HttpRequest& request)
{
    if (!SonyGate::refusesUrl(request.url.view()))
        return false;
    log::info("[NET] legacy profile: refused a core request to Sony");
    return true;
}

}
