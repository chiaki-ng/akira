#include "network/sony_dns_checker.hpp"
#include "network/nifm_session.hpp"
#include "network/custom_dns.hpp"
#include "log/log.hpp"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <switch.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstring>

namespace akira::network {
namespace {

DnsVerdict queryServer(libchiaking::platform::IpAddress server, const char* domain)
{
    const auto answer = DnsClient(std::chrono::milliseconds(500)).queryA(server, domain);
    if (!answer) {
        log::error(
            "[NET] dns_probe_fail domain={} server={} step={} os_errno={} os_error=\"{}\"",
            domain, libchiaking::platform::to_string(server), DnsClient::stepName(answer.error().step), answer.error().osErrno,
            answer.error().osErrno ? std::strerror(answer.error().osErrno) : "-");
        return DnsVerdict::Inconclusive;
    }
    const DnsVerdict verdict = classifySonyAnswer(*answer);
    if (verdict == DnsVerdict::Blocked)
        log::error("[NET] dns_probe_fail domain={} server={} step=blocked_answer",
            domain, libchiaking::platform::to_string(server));
    else if (verdict == DnsVerdict::Inconclusive)
        log::error("[NET] dns_probe_fail domain={} server={} step=invalid_or_empty_answer os_errno=0 os_error=\"-\"",
            domain, libchiaking::platform::to_string(server));
    return verdict;
}

const char* verdictName(DnsVerdict verdict)
{
    switch (verdict) {
        case DnsVerdict::Blocked: return "blocked";
        case DnsVerdict::Reachable: return "reachable";
        default: return "inconclusive";
    }
}

} // namespace

NetworkFacts readNetworkFacts(const CustomDns& dns)
{
    NetworkFacts facts;
    for (const libchiaking::platform::IpAddress& server : dns.resolvers())
        facts.akiraDns.push_back(libchiaking::platform::to_string(server));
    const auto nifm = NifmSession::open();
    const auto config = nifm ? nifm->ipConfig() : std::unexpected(nifm.error());
    if (!config || config->address.is_unspecified())
        return facts;
    facts.address = libchiaking::platform::to_string(config->address);
    for (const libchiaking::platform::IpAddress& server : { config->primaryDns, config->secondaryDns })
        if (!server.is_unspecified())
            facts.systemDns.push_back(libchiaking::platform::to_string(server));
    return facts;
}

SonyDnsReport checkSonyDnsAtStartup(const CustomDns& dns)
{
    SonyDnsReport report;
    const auto nifm = NifmSession::open();
    const auto config = nifm ? nifm->ipConfig() : std::unexpected(nifm.error());
    if (!config || config->address.is_unspecified()) {
        log::info("[NET] dns_probe skipped: no connected IP configuration (rc=0x{:08x})",
            static_cast<unsigned int>(config ? 0 : config.error()));
        return report;
    }

    const std::vector<libchiaking::platform::IpAddress> dnsServers = dns.resolvers();

    for (const libchiaking::platform::IpAddress& serverIp : dnsServers) {
        DnsServerStatus server;
        server.address = libchiaking::platform::to_string(serverIp);
        for (size_t i = 0; i < SonyDnsDomains.size(); ++i)
            server.domains[i] = queryServer(serverIp, SonyDnsDomains[i]);

        log::info(
            "[NET] dns_probe server={} auth={} profile={} failed_domains={}",
            server.address, verdictName(server.domains[0]), verdictName(server.domains[1]), server.failedCount());
        report.servers.push_back(std::move(server));
    }
    return report;
}

} // namespace akira::network
