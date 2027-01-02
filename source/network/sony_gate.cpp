#include "network/sony_gate.hpp"

#include "network/custom_dns.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace akira::network {

SonyGate::Pass::Pass()
{
    ++threadPasses_;
    passes_.fetch_add(1, std::memory_order_acq_rel);
}

SonyGate::Pass::~Pass()
{
    passes_.fetch_sub(1, std::memory_order_acq_rel);
    --threadPasses_;
}

void SonyGate::close(bool closed)
{
    closed_.store(closed, std::memory_order_release);
}

bool SonyGate::isClosed()
{
    return closed_.load(std::memory_order_acquire);
}

bool SonyGate::refuses(std::string_view host)
{
    return isClosed() && passes_.load(std::memory_order_acquire) == 0 && isSony(host);
}

bool SonyGate::isSony(std::string_view host)
{
    if (host.empty())
        return false;
    std::string name(host);
    std::ranges::transform(name, name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return CustomDns::isSonyHost(name);
}

bool SonyGate::refusesUrl(std::string_view url)
{
    return isClosed() && threadPasses_ == 0 && isSony(hostOf(url));
}

std::string_view SonyGate::hostOf(std::string_view url)
{
    const std::size_t scheme = url.find("://");
    std::string_view rest = scheme == std::string_view::npos ? url : url.substr(scheme + 3);
    rest = rest.substr(0, rest.find_first_of("/?#"));
    if (const std::size_t at = rest.rfind('@'); at != std::string_view::npos)
        rest.remove_prefix(at + 1);
    if (rest.starts_with('['))
        return rest.substr(1, rest.find(']') == std::string_view::npos ? std::string_view::npos : rest.find(']') - 1);
    if (const std::size_t colon = rest.rfind(':'); colon != std::string_view::npos)
        rest = rest.substr(0, colon);
    return rest;
}

}
