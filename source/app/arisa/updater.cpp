#include "app/arisa/updater.hpp"

#include <cstdio>
#include <ctime>
#include <format>
#include <utility>

#include "app/app_settings.hpp"
#include "app/notifier.hpp"
#include "app/strings.hpp"
#include "app/ui_dispatcher.hpp"
#include "app/version.hpp"
#include "platform/factory.hpp"
#include "settings/settings_store.hpp"
#include "util/http_pool.hpp"

namespace akira::app::arisa {

Updater::Updater(Services& services)
    : services(services)
{
}

Updater::~Updater()
{
    alive->store(false);
    cancelled->store(true);
}

void Updater::check(std::string channel, std::function<void(UpdateCheck)> done)
{
    platform::UpdateProvider& updates = services.platform.updates();
    services.http.submit([this, &services = services, guard = alive, channel = std::move(channel), done = std::move(done),
                             &updates](HttpSession&) {
        platform::UpdateCheckResult checked = updates.checkForUpdate(channel);
        services.dispatcher.postWhile(guard, [this, checked = std::move(checked), done] {
            if (!checked)
            {
                done(UpdateCheck{ .outcome = UpdateCheck::Outcome::Failed });
                return;
            }
            if (!*checked)
            {
                done(UpdateCheck{ .outcome = UpdateCheck::Outcome::UpToDate });
                return;
            }
            offered = **checked;
            done(UpdateCheck{ .outcome = UpdateCheck::Outcome::Available, .version = offered->version, .notes = offered->notes });
        });
    });
}


void Updater::checkOnLaunch(Notifier& notifier)
{
    if (!services.appSettings.autoCheckUpdates() || app::version::isDev())
        return;
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    const std::int64_t last = services.appSettings.lastUpdateCheck();
    if (last != 0 && now - last < launchCheckInterval)
        return;
    services.appSettings.setLastUpdateCheck(now);
    services.store.save();
    check(services.appSettings.updateChannel(), [this, &notifier](UpdateCheck result) {
        if (result.outcome == UpdateCheck::Outcome::Available)
            notifier.notify(services.strings.format("akira/update/available", result.version));
    });
}


void Updater::simulate(std::string server, std::function<void(UpdateCheck)> done)
{
    std::string base = server;
    if (!base.starts_with("http://") && !base.starts_with("https://"))
        base = "http://" + base;
    platform::UpdateInfo info;
    info.channel = services.appSettings.updateChannel();
    info.version = "9.9.9";
    info.tag = "v9.9.9";
    info.notes = std::format("### Simulated release\n\n- Served from {}\n- Stands in for the GitHub release notes\n- Long enough to check the list layout\n\n### Fixes\n\n- Installing an update no longer fails with a file-exists error\n- The download shows its size while it runs", base);
    info.nroUrl = base + "/akira.nro";
    info.sha256Url = base + "/SHA256SUMS";
    offered = info;
    done(UpdateCheck{ .outcome = UpdateCheck::Outcome::Available, .version = info.version, .notes = info.notes });
}


void Updater::run(Services& services, const std::shared_ptr<std::atomic<bool>>& alive,
    const std::shared_ptr<std::atomic<bool>>& cancelled, const platform::UpdateInfo& info,
    const std::function<void(UpdateProgress)>& progress)
{
    platform::UpdateProvider& updates = services.platform.updates();
    auto report = [&services, &alive, progress](UpdateProgress step) {
        services.dispatcher.postWhile(alive, [progress, step = std::move(step)] { progress(step); });
    };
    const std::string sha = info.sha256.empty() ? updates.fetchExpectedSha256(info).value_or(std::string{}) : info.sha256;
    int last = -1;
    const auto downloaded = updates.download(info, [&](std::int64_t received, std::int64_t total) {
        if (cancelled->load())
            return false;
        const int percent = total > 0 ? static_cast<int>((received * 100) / total) : 0;
        if (percent != last)
        {
            last = percent;
            report(UpdateProgress{ .stage = UpdateProgress::Stage::Downloading, .received = received, .total = total });
        }
        return true;
    });
    if (!downloaded)
    {
        if (!cancelled->load())
            report(UpdateProgress{ .stage = UpdateProgress::Stage::Failed,
                .error = services.strings.text("akira/update/failed") + "\n" + downloaded.error() });
        return;
    }
    if (cancelled->load())
    {
        std::remove(downloaded->c_str());
        return;
    }
    report(UpdateProgress{ .stage = UpdateProgress::Stage::Verifying });
    if (auto verified = updates.verify(*downloaded, sha, info.size); !verified)
    {
        std::remove(downloaded->c_str());
        report(UpdateProgress{ .stage = UpdateProgress::Stage::Failed,
            .error = services.strings.text("akira/update/verify_failed") + "\n" + verified.error() });
        return;
    }
    if (auto applied = updates.applyDownloaded(*downloaded); !applied)
    {
        report(UpdateProgress{ .stage = UpdateProgress::Stage::Failed,
            .error = services.strings.text("akira/update/install_failed") + "\n" + applied.error() });
        return;
    }
    report(UpdateProgress{ .stage = UpdateProgress::Stage::Installed });
}


void Updater::install(std::function<void(UpdateProgress)> progress)
{
    if (!offered)
    {
        progress(UpdateProgress{ .stage = UpdateProgress::Stage::Failed, .error = services.strings.text("akira/update/failed") });
        return;
    }
    cancelled->store(false);
    services.http.submit([&services = services, guard = alive, cancelled = cancelled, info = *offered,
                             progress = std::move(progress)](HttpSession&) {
        if (guard->load())
            run(services, guard, cancelled, info, progress);
    });
}


void Updater::cancel()
{
    cancelled->store(true);
}

}
