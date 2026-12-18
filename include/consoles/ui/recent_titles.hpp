#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <libchiaking/consoles.hpp>
#include <libchiaking/platform/platform.hpp>

#include "accounts/accounts.hpp"
#include "consoles/recent_play.hpp"
#include "consoles/ui/console_starter.hpp"
#include "consoles/ui/recent_shelf.hpp"

namespace akira::app {
struct Services;
}

namespace akira::consoles {
class Host;
}

namespace akira::consoles::ui {

class RecentTitles {
public:
    RecentTitles(app::Services& services, RecentShelf& recent, ConsoleStarter& starter, std::function<void(Host&)> play);
    ~RecentTitles();

    RecentTitles(const RecentTitles&) = delete;
    RecentTitles& operator=(const RecentTitles&) = delete;

    void refresh();
    void launch(const std::string& catalogName, const std::string& titleId);

private:
    using Clock = std::chrono::steady_clock;
    using Installed = std::vector<libchiaking::consoles::InstalledTitle>;

    static constexpr std::chrono::minutes freshFor{ 10 };
    static constexpr std::size_t galleryLimit = 8;

    auto chosenHost() const -> std::optional<std::string>;
    static auto played(const Installed& titles) -> std::vector<RecentPlay::Title>;
    void show(const std::string& catalogName, Installed titles);
    void loadBanner(const std::string& catalogName);
    void loadArt(const std::string& catalogName, const RecentPlay::Title& chosen, const accounts::Accounts::User& user,
        bool latest);
    void started(const std::string& catalogName, const std::string& name,
        libchiaking::Expected<libchiaking::consoles::StartState, libchiaking::consoles::StartFailure> outcome);

    app::Services& services;
    RecentShelf& recent;
    ConsoleStarter& starter;
    std::function<void(Host&)> play;
    Installed installed;
    std::string shownFor;
    std::optional<Clock::time_point> freshUntil;
    libchiaking::platform::StopSource stop;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
};

}
