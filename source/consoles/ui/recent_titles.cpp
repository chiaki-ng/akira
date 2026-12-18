#include "consoles/ui/recent_titles.hpp"

#include <algorithm>
#include <utility>
#include <variant>

#include <libchiaking/catalog.hpp>

#include "app/services.hpp"
#include "app/strings.hpp"
#include "app/ui_dispatcher.hpp"
#include "consoles/host.hpp"
#include "consoles/host_catalog.hpp"
#include "log/log.hpp"
#include "play/chiaki_core.hpp"
#include "settings/developer_settings.hpp"
#include "util/http.hpp"
#include "util/http_pool.hpp"

namespace akira::consoles::ui {

RecentTitles::RecentTitles(app::Services& services, RecentShelf& recent, ConsoleStarter& starter,
    std::function<void(Host&)> play)
    : services(services)
    , recent(recent)
    , starter(starter)
    , play(std::move(play))
{
}

RecentTitles::~RecentTitles()
{
    *alive = false;
    static_cast<void>(stop.request_stop());
}

auto RecentTitles::chosenHost() const -> std::optional<std::string>
{
    for (const auto& [name, entry] : services.hosts.entries())
        if (entry && entry->isPS5() && entry->isRegistered() && entry->getConsole())
            return name;
    return std::nullopt;
}

void RecentTitles::refresh()
{
    const std::optional<std::string> chosen = chosenHost();
    Host* target = chosen ? services.hosts.find(*chosen) : nullptr;
    accounts::Accounts* accounts = services.core.accounts();
    accounts::Accounts::User user = accounts ? accounts->activeUser() : nullptr;
    if (!target || !user || !user->has_psn_account())
    {
        shownFor.clear();
        freshUntil.reset();
        installed.clear();
        recent.clear();
        return;
    }
    const std::string name = *chosen;
    if (name == shownFor && freshUntil && Clock::now() < *freshUntil)
        return;
    shownFor = name;
    freshUntil = Clock::now() + freshFor;
    static_cast<void>(stop.request_stop());
    stop = libchiaking::platform::StopSource{};
    services.http.submit([this, &services = services, guard = alive, name, console = target->getConsole(), user = std::move(user),
                             stop = this->stop.token()](HttpSession&) {
        auto titles = console->titles(*user, stop);
        if (!titles)
        {
            log::warning("[CONSOLES] recently played on {} unavailable: reason {}", name,
                static_cast<int>(titles.error().reason));
            return;
        }
        log::info("[CONSOLES] {} installed titles on {}", titles->size(), name);
        services.dispatcher.post([this, guard, name, listed = std::move(*titles)]() mutable {
            if (*guard)
                show(name, std::move(listed));
        });
    });
}

auto RecentTitles::played(const Installed& titles) -> std::vector<RecentPlay::Title>
{
    std::vector<RecentPlay::Title> made;
    made.reserve(titles.size());
    for (const libchiaking::consoles::InstalledTitle& title : titles)
    {
        std::optional<RecentPlay::Clock::time_point> used;
        if (title.last_used())
            used = title.last_used()->at;
        made.push_back(RecentPlay::Title{ .titleId = title.title_id(),
            .name = title.name(),
            .coverUrl = title.cover_url(),
            .conceptId = title.concept_id(),
            .ps5 = title.platform() == libchiaking::consoles::Generation::ps5,
            .lastUsed = used,
            .recentlyPlayed = title.recently_played() });
    }
    return made;
}

void RecentTitles::show(const std::string& catalogName, Installed titles)
{
    if (catalogName != shownFor)
        return;
    Host* target = services.hosts.find(catalogName);
    if (!target)
        return;
    installed = std::move(titles);
    recent.show(catalogName, target->getHostName(), RecentPlay(played(installed)));
    loadBanner(catalogName);
}

void RecentTitles::loadBanner(const std::string& catalogName)
{
    const std::vector<RecentPlay::Title>& titles = recent.view().get().titles;
    if (titles.empty())
    {
        log::info("[CONSOLES] no recently played title on {}; the card keeps its plain look", catalogName);
        return;
    }
    accounts::Accounts* accounts = services.core.accounts();
    accounts::Accounts::User user = accounts ? accounts->activeUser() : nullptr;
    if (!user)
    {
        log::warning("[CONSOLES] layered art of {} skipped: no active account", catalogName);
        return;
    }
    const std::size_t shown = std::min(titles.size(), galleryLimit);
    for (std::size_t index = 0; index < shown; ++index)
        loadArt(catalogName, titles[index], user, index == 0);
}

void RecentTitles::loadArt(const std::string& catalogName, const RecentPlay::Title& chosen,
    const accounts::Accounts::User& user, bool latest)
{
    const std::optional<libchiaking::catalog::ConceptId> conceptId = libchiaking::catalog::ConceptId::parse(chosen.conceptId);
    if (!conceptId)
    {
        log::warning("[CONSOLES] layered art of {} skipped: concept id '{}' does not parse", chosen.name, chosen.conceptId);
        return;
    }
    services.http.submit([this, &services = services, guard = alive, catalogName, chosen, conceptId = *conceptId, user, latest,
                             stop = this->stop.token()](HttpSession&) {
        auto details = services.core.chiaki().catalog().details_of(*user, conceptId, stop);
        if (stop.stop_requested())
            return;
        if (!details)
        {
            log::info("[CONSOLES] layered art of {} unanswered (reason {})", chosen.name,
                static_cast<int>(details.error().reason()));
            return;
        }
        RecentShelf::Banner banner{ .catalogName = catalogName, .titleId = chosen.titleId, .lastUsed = chosen.lastUsed };
        const auto* art = details->key_art ? &details->key_art->choice() : nullptr;
        if (const auto* layered = art ? std::get_if<libchiaking::catalog::LayeredArt>(art) : nullptr)
        {
            banner.background = layered->background.url();
            banner.hero = layered->hero.url();
            banner.logo = layered->logo.url();
        }
        else if (const auto* hub = art ? std::get_if<libchiaking::catalog::GameHubArt>(art) : nullptr)
        {
            banner.background = hub->cover.url();
            if (hub->logo)
                banner.logo = hub->logo->url();
        }
        else
        {
            log::info("[CONSOLES] {} has no key art; it stays out of the loading art", chosen.name);
            return;
        }
        log::info("[CONSOLES] layered art ready for {}", chosen.name);
        services.dispatcher.post([this, guard, latest, banner = std::move(banner)]() mutable {
            if (!*guard)
                return;
            if (latest)
                recent.showBanner(banner);
            recent.exhibit(std::move(banner));
        });
    });
}

void RecentTitles::launch(const std::string& catalogName, const std::string& titleId)
{
    Host* target = services.hosts.find(catalogName);
    const auto title = std::ranges::find_if(installed,
        [&titleId](const libchiaking::consoles::InstalledTitle& listed) { return listed.title_id() == titleId; });
    accounts::Accounts* accounts = services.core.accounts();
    accounts::Accounts::User user = accounts ? accounts->activeUser() : nullptr;
    if (!target || title == installed.end() || !user || !target->getConsole())
        return;
    log::info("[CONSOLES] starting {} on {}", title->name(), catalogName);
    recent.launch(titleId);
    starter.prepare(*target, services.strings.format("akira/hosts/recent_starting", title->name()));
    if (services.developer.loadingPreview())
        return;
    services.http.submit([this, &services = services, guard = alive, catalogName, chosen = *title, console = target->getConsole(),
                             user = std::move(user), stop = this->stop.token()](HttpSession&) {
        auto started = console->start(chosen, *user, nullptr, stop);
        services.dispatcher.post([this, guard, catalogName, name = chosen.name(), started = std::move(started)]() mutable {
            if (*guard)
                this->started(catalogName, name, std::move(started));
        });
    });
}

void RecentTitles::started(const std::string& catalogName, const std::string& name,
    libchiaking::Expected<libchiaking::consoles::StartState, libchiaking::consoles::StartFailure> outcome)
{
    if (!outcome || *outcome == libchiaking::consoles::StartState::failed)
        log::warning("[CONSOLES] {} did not start on {}: reason {}; connecting anyway", name, catalogName,
            outcome ? -1 : static_cast<int>(outcome.error().reason));
    else
        log::info("[CONSOLES] {} started on {}; connecting", name, catalogName);
    Host* target = services.hosts.find(catalogName);
    if (!target || !starter.prepared(*target))
    {
        log::info("[CONSOLES] {} start on {} was cancelled; not connecting", name, catalogName);
        recent.landed();
        return;
    }
    play(*target);
}

}
