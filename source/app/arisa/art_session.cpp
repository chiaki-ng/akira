#include "app/arisa/art_session.hpp"

#include <arisa/provider/browser/url.hpp>
#include <arisa/provider/error.hpp>

#include <algorithm>
#include <expected>
#include <string>
#include <utility>

namespace akira::app::arisa {

namespace async = ::arisa::async;
namespace components = ::arisa::components;
namespace provider = ::arisa::provider;

ArtSession::ArtSession(akira::art::Source& source)
    : shared([held = std::ref(source)](components::UrlRequest request) { return load(held, std::move(request)); })
{
}

auto ArtSession::request(const akira::art::Address& address) -> std::optional<components::UrlRequest>
{
    if (address.empty())
        return std::nullopt;
    auto parsed = provider::Url::create(address.url());
    if (!parsed)
        return std::nullopt;
    return components::UrlRequest(std::move(*parsed),
        { { .name = std::string(kindHeader), .value = std::to_string(std::to_underlying(address.kind())) } });
}

auto ArtSession::kindOf(const components::UrlRequest& request) -> std::optional<akira::art::Kind>
{
    const auto header = std::ranges::find(request.headers(), kindHeader, &components::UrlRequest::Header::name);
    if (header == request.headers().end())
        return std::nullopt;
    const auto kind = std::ranges::find_if(akira::art::everyKind,
        [&header](akira::art::Kind each) { return header->value == std::to_string(std::to_underlying(each)); });
    if (kind == akira::art::everyKind.end())
        return std::nullopt;
    return *kind;
}

ArtSession::Fetch::Fetch(akira::art::Source& source, akira::art::Address address)
    : source(source)
    , address(std::move(address))
{
}

auto ArtSession::Fetch::begin(async::Work work) -> async::Job
{
    auto [made, ticket] = async::Job::create(std::move(work));
    source.get().fetch(address, [slot = slot, ticket = std::move(ticket)](std::optional<akira::art::Source::Bytes> bytes) mutable {
        *slot = std::move(bytes);
        ticket.run();
    });
    return std::move(made);
}

auto ArtSession::load(std::reference_wrapper<akira::art::Source> source, components::UrlRequest request) -> async::Task<Bytes>
{
    const std::optional<akira::art::Kind> kind = kindOf(request);
    if (!kind)
        co_return std::unexpected(provider::ProviderError{ provider::ProviderErrorCode::not_found });
    std::optional<akira::art::Source::Bytes> fetched =
        co_await Fetch(source.get(), akira::art::Address(std::string(request.url().value()), *kind));
    if (!fetched)
        co_return std::unexpected(provider::ProviderError{ provider::ProviderErrorCode::not_found });
    co_return std::move(*fetched);
}

}
