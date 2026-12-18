#include "app/arisa/upkeep.hpp"

#include <ctime>
#include <iterator>
#include <utility>

#include "accounts/account_settings.hpp"
#include "app/app_settings.hpp"
#include "app/ghash_benchmark.hpp"
#include "app/strings.hpp"
#include "app/ui_dispatcher.hpp"
#include "consoles/discovery_manager.hpp"
#include "log/log.hpp"
#include "play/chiaki_core.hpp"
#include "settings/developer_settings.hpp"
#include "trophies/trophy_manager.hpp"
#include "util/http.hpp"
#include "util/http_pool.hpp"
#include "util/text_format.hpp"

namespace akira::app::arisa {

Upkeep::Upkeep(Services& services, std::function<void()> refreshConsoles, std::function<void()> trophiesFlushed,
    std::function<void()> stop)
    : services(services)
    , refreshConsoles(std::move(refreshConsoles))
    , trophiesFlushed(std::move(trophiesFlushed))
    , stop(std::move(stop))
    , updater(services)
{
}

Upkeep::~Upkeep()
{
    alive->store(false);
    stopBenchmark();
}

auto Upkeep::discoveryLog() const -> DiscoveryLog
{
    return DiscoveryLog{ .version = consoles::DiscoveryManager::getDiscoveryLogVersion(),
        .lines = consoles::DiscoveryManager::getDiscoveryLogSnapshot(),
        .enabled = services.developer.discoveryLog() };
}

auto Upkeep::discoveryLogVersion() const -> std::uint64_t
{
    return consoles::DiscoveryManager::getDiscoveryLogVersion();
}

void Upkeep::clearDiscoveryLog()
{
    consoles::DiscoveryManager::clearDiscoveryLog();
}

void Upkeep::runBenchmark(std::function<void(std::string)> line, std::function<void()> done)
{
    stopBenchmark();
    play::ChiakiCore& core = services.core;
    auto deliver = [&services = services, guard = alive, line](std::string text) {
        services.dispatcher.postWhile(guard, [line, text = std::move(text)] { line(text); });
    };
    auto started = libchiaking::platform::Thread::start(core.threading(), "benchmark", libchiaking::platform::ThreadRole::crypto,
        [&services = services, guard = alive, &core, deliver, done](libchiaking::platform::StopToken token) {
            GhashBenchmark(core.crypto(), core.clock(), services.strings).run(token, deliver);
            services.dispatcher.postWhile(guard, done);
        });
    if (!started)
    {
        line(services.strings.text("akira/benchmark/error_thread"));
        done();
        return;
    }
    benchmark = std::move(started).value();
}

void Upkeep::stopBenchmark()
{
    static_cast<void>(benchmark.request_stop());
    benchmark = libchiaking::platform::Thread{};
}

auto Upkeep::legacyProfile() const -> bool
{
    return services.accounts.isLegacyProfileActive();
}

auto Upkeep::localSubnet() const -> std::string
{
    return services.discovery.getLocalSubnetCidr();
}

void Upkeep::restartDiscovery()
{
    if (!services.discovery.isServiceEnabled())
        return;
    services.discovery.setServiceEnabled(false);
    services.discovery.setServiceEnabled(true);
}

void Upkeep::flushTrophyCache()
{
    services.trophies.flushCache();
    if (trophiesFlushed)
        trophiesFlushed();
}

void Upkeep::accountNameDisplayChanged()
{
    if (refreshConsoles)
        refreshConsoles();
}

void Upkeep::consolesChanged()
{
    if (refreshConsoles)
        refreshConsoles();
}

void Upkeep::runTlsProbe(HttpSession& session, const std::function<void(std::string)>& show)
{
    struct Case {
        const char* url;
        bool expectOk;
        const char* what;
    };
    static constexpr Case cases[] = {
        { "https://badssl.com/", true, "control (valid chain)" },
        { "https://expired.badssl.com/", false, "expired certificate" },
        { "https://wrong.host.badssl.com/", false, "hostname mismatch" },
        { "https://self-signed.badssl.com/", false, "self-signed" },
        { "https://untrusted-root.badssl.com/", false, "untrusted root" },
    };
    log::info("tlsprobe: ===== TLS verification probe (certinfo path) =====");
    show("running...");
    int failures = 0;
    int done = 0;
    for (const Case& probe : cases)
    {
        HttpRequest request;
        request.url = probe.url;
        request.certInfo = true;
        request.timeoutSec = 15;
        request.followLocation = false;
        const HttpResponse response = session.perform(request);
        const bool connected = !response.transportFailed();
        const bool expected = connected == probe.expectOk;
        if (!expected)
            ++failures;
        log::info("tlsprobe: {} {} -> {} ({})", expected ? "PASS" : "FAIL", probe.what, connected ? "connected" : "rejected",
            response.error.empty() ? "no transport error" : response.error);
        ++done;
        show(akira::text::format("{}/{} checked, {} unexpected - {} {}", done, std::size(cases), failures,
            expected ? "ok:" : "UNEXPECTED:", probe.what));
    }
    if (failures == 0)
    {
        log::info("tlsprobe: ===== all cases as expected: the service verifies this path =====");
        show("PASS - service verifies CA, hostname and expiry");
        return;
    }
    log::error("tlsprobe: ===== {} case(s) UNEXPECTED: do not rely on the service here =====", failures);
    show(akira::text::format("FAIL - {} of 5 unexpected, see log", failures));
}

void Upkeep::probeTls(std::function<void(std::string)> report)
{
    services.http.submit([&services = services, guard = alive, report = std::move(report)](HttpSession& session) {
        if (!guard->load())
            return;
        runTlsProbe(session, [&services, guard, report](std::string text) {
            services.dispatcher.postWhile(guard, [report, text = std::move(text)] { report(text); });
        });
    });
}

void Upkeep::checkOnLaunch(Notifier& notifier)
{
    updater.checkOnLaunch(notifier);
}

void Upkeep::checkForUpdate(std::string channel, std::function<void(UpdateCheck)> done)
{
    updater.check(std::move(channel), std::move(done));
}

void Upkeep::simulateUpdate(std::string server, std::function<void(UpdateCheck)> done)
{
    updater.simulate(std::move(server), std::move(done));
}

void Upkeep::installUpdate(std::function<void(UpdateProgress)> progress)
{
    updater.install(std::move(progress));
}

void Upkeep::cancelUpdate()
{
    updater.cancel();
}

void Upkeep::quit()
{
    if (stop)
        stop();
}

}
