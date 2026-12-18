#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "app/services.hpp"
#include "platform/updates/update_info.hpp"
#include "settings/maintenance.hpp"

namespace akira::app {
class Notifier;
}

namespace akira::app::arisa {

class Updater {
public:
    using UpdateCheck = settings::Maintenance::UpdateCheck;
    using UpdateProgress = settings::Maintenance::UpdateProgress;

    explicit Updater(Services& services);
    ~Updater();

    Updater(const Updater&) = delete;
    Updater& operator=(const Updater&) = delete;

    void check(std::string channel, std::function<void(UpdateCheck)> done);
    void checkOnLaunch(Notifier& notifier);
    void simulate(std::string server, std::function<void(UpdateCheck)> done);
    void install(std::function<void(UpdateProgress)> progress);
    void cancel();

private:
    static constexpr std::int64_t launchCheckInterval = 86400;

    static void run(Services& services, const std::shared_ptr<std::atomic<bool>>& alive,
        const std::shared_ptr<std::atomic<bool>>& cancelled, const platform::UpdateInfo& info,
        const std::function<void(UpdateProgress)>& progress);

    Services& services;
    std::optional<platform::UpdateInfo> offered;
    std::shared_ptr<std::atomic<bool>> cancelled = std::make_shared<std::atomic<bool>>(false);
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
};

}
