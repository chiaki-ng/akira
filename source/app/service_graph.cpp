#include "app/service_graph.hpp"

#include <condition_variable>
#include <mutex>

#include <curl/curl.h>

#include <chrono>
#include <cstdio>

#include "akira_version.h"
#include "app/boot_trace.hpp"
#include "app/curl_global.hpp"
#include "log/app_log.hpp"
#include "log/log.hpp"
#include "log/log_files.hpp"
#include "util/http.hpp"

namespace akira::app {

ServiceGraph::ServiceGraph(UiSeams seams)
    : seams(seams)
    , resolverHook(dns)
    , store((BootTrace::stage("settings"), SettingsDirectory))
    , developer_(store)
    , stream(store, fsr4k())
    , controllers(store)
    , networkSettings(store, [this](const std::vector<libchiaking::platform::IpAddress>& servers) { dns.configure(servers); })
    , accountSettings(store, [](bool legacy) { httpSetSonyBlocked(legacy); })
    , consoleSettings(store)
    , appSettings_(store)
    , shareSettings(store)
    , streamState(stream, developer_)
{
    store.finishLoading();
}

ServiceGraph::~ServiceGraph() = default;

bool ServiceGraph::fsr4k()
{
    return (platform::PlatformFactory::fixedCapabilities() & platform::PlatformCapability::fsr_4k)
        == platform::PlatformCapability::fsr_4k;
}

void ServiceGraph::prepareProcess()
{
    BootTrace::install("akira", AKIRA_VERSION_STRING, "/switch/akira/logs");
    if (std::freopen("sdmc:/switch/akira/logs/akira-stderr.txt", "w", stderr))
        std::setvbuf(stderr, nullptr, _IONBF, 0);
    log::Log::process().setLevel(log::Level::info);
}

void ServiceGraph::openLog()
{
    developer_.applyChiakiLogVerbosity();
    if (developer_.fileLogging())
        log::AppLog::open(log::LogFiles::appLogPath());
    BootTrace::stage("log open");
    log::info("akira {} starting", AKIRA_VERSION_STRING);
}

void ServiceGraph::startFfmpegLog()
{
    ffmpegLog.emplace(developer_);
}

bool ServiceGraph::startCurl()
{
    BootTrace::stage("curl init");
    auto started = CurlGlobal::start();
    if (!started)
    {
        log::error("[NET] curl_global_init failed code={} reason=\"{}\"",
            static_cast<int>(started.error()), curl_easy_strerror(started.error()));
        return false;
    }
    curl.emplace(std::move(*started));
    return true;
}

std::function<void()> ServiceGraph::signInRenewed()
{
    return {};
}

void ServiceGraph::startCore()
{
    BootTrace::stage("core init");
    core.emplace(play::ChiakiCore::Settings{
                     .store = store,
                     .developer = developer_,
                     .accounts = accountSettings,
                     .consoles = consoleSettings,
                 },
        seams.dispatcher, signInRenewed());
    BootTrace::stage("post core");
    if (!core->opened())
        log::error("[CORE] running without the core: streaming, sign-in and discovery are unavailable");
}

void ServiceGraph::startServices()
{
    BootTrace::stage("services");
    hosts.emplace(consoleSettings, accountSettings, appSettings_, store, seams.dispatcher, *core);
    http.emplace(core->threading());
    wireGuard.emplace(developer_, *core);
    art.emplace(*http, seams.dispatcher);
    trophies.emplace(*http, *art, seams.dispatcher, *core);
    factory = platform::PlatformFactory::create(platform::PlatformServices{
        .stream = stream,
        .streamState = streamState,
        .controllers = controllers,
        .developer = developer_,
        .app = appSettings_,
        .wireGuard = *wireGuard,
        .threading = core->threading(),
        .gpu = seams.gpu,
        .rumble = seams.rumble,
        .overlayPalette = seams.overlayPalette,
    });
    discovery.emplace(*hosts, store, networkSettings, developer_, accountSettings, *wireGuard, seams.dispatcher,
        seams.window, *core);
    preferences.emplace(stream, networkSettings, developer_, *factory, *wireGuard);
    session.emplace(*factory, streamState, controllers, developer_, seams.window, core->threading(), seams.audio);
    services_.emplace(Services{
        .dispatcher = seams.dispatcher,
        .window = seams.window,
        .strings = seams.strings,
        .store = store,
        .developer = developer_,
        .stream = stream,
        .controllers = controllers,
        .networkSettings = networkSettings,
        .accounts = accountSettings,
        .consoleSettings = consoleSettings,
        .appSettings = appSettings_,
        .shareSettings = shareSettings,
        .hosts = *hosts,
        .streamState = streamState,
        .dns = dns,
        .http = *http,
        .platform = *factory,
        .wireGuard = *wireGuard,
        .discovery = *discovery,
        .discoveryGate = discoveryGate,
        .registration = registration,
        .preferences = *preferences,
        .session = *session,
        .trophies = *trophies,
        .art = *art,
        .core = *core,
    });
}

void ServiceGraph::followFocus()
{
    focusWatches.push_back(seams.window.watchFocus([](bool focused) {
        if (focused)
            httpMarkConnectionsStale();
    }));
    focusWatches.push_back(seams.window.watchFocus([this](bool focused) {
        if (focused && core)
            core->http().drop_connections("applet regained focus");
    }));
}

void ServiceGraph::startAsyncLogging()
{
    using namespace std::chrono_literals;
    log::Log::process().setAsync(true);
    if (const curl_version_info_data* curlInfo = curl_version_info(CURLVERSION_NOW))
    {
        log::info(
            "[NET] curl_runtime version={} ssl={} features=0x{:x} ipv6={} async_dns={}",
            curlInfo->version ? curlInfo->version : "-",
            curlInfo->ssl_version ? curlInfo->ssl_version : "-",
            static_cast<unsigned long long>(curlInfo->features),
            (curlInfo->features & CURL_VERSION_IPV6) != 0,
            (curlInfo->features & CURL_VERSION_ASYNCHDNS) != 0);
    }
    logFlush = std::jthread([](std::stop_token stop) {
        std::mutex idle;
        std::condition_variable_any wake;
        std::unique_lock lock(idle);
        while (!stop.stop_requested())
        {
            wake.wait_for(lock, stop, 250ms, [&stop] { return stop.stop_requested(); });
            log::Log::process().flush();
        }
    });
    log::info("Async logging enabled via thread pool");

    log::info("Chiaki library initialized");
}

void ServiceGraph::shutDown()
{
    log::info("Application exiting");

    logFlush = {};
    focusWatches.clear();

    discovery->setServiceEnabled(false);
    for (auto& [name, host] : hosts->entries())
    {
        if (host)
        {
            host->abandonRegistration();
            host->releaseConsole();
        }
    }

    trophies->stop();
    http->stop();

    wireGuard->disconnect();

    services_.reset();
    session.reset();
    preferences.reset();
    discovery.reset();
    factory.reset();
    trophies.reset();
    art.reset();
    wireGuard.reset();
    http.reset();
    hosts.reset();
    core.reset();

    curl.reset();

    log::Log::process().flush();
}

}
