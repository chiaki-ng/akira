#include "trophies/trophy_manager.hpp"
#include "art/address.hpp"
#include "art/library.hpp"
#include "play/chiaki_core.hpp"
#include "util/http.hpp"
#include "util/http_pool.hpp"
#include "log/log.hpp"
#include "util/text_format.hpp"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <format>
#include <ranges>
#include <system_error>
#include <utility>

#include <sys/stat.h>
#include <unistd.h>

namespace akira::trophies {

namespace platform = libchiaking::platform;
namespace trophies = libchiaking::trophies;
namespace catalog = libchiaking::catalog;
using libchiaking::users::Unanswered;

TrophyManager::TrophyManager(HttpPool& http, akira::art::Library& art, app::UiDispatcher& dispatcher, play::ChiakiCore& core)
    : http(http), art(art), dispatcher(dispatcher), core(core)
{
    dropLegacyCache();
}

TrophyManager::~TrophyManager()
{
    stop();
}

void TrophyManager::stop()
{
    std::shared_ptr<platform::StopSource> stopping;
    {
        std::lock_guard<std::mutex> lock(mutex);
        generation++;
        stopping = stopSource;
    }
    static_cast<void>(stopping->request_stop());
}

int64_t TrophyManager::nowSeconds()
{
    return static_cast<int64_t>(std::time(nullptr));
}

void TrophyManager::dropLegacyCache()
{
    std::error_code ignored;
    std::filesystem::remove(LEGACY_RATELIMIT_PATH, ignored);

    std::vector<std::filesystem::path> legacy;
    for (std::filesystem::directory_iterator entry(TROPHY_CACHE_DIR, ignored), end; !ignored && entry != end;
         entry.increment(ignored))
    {
        if (entry->path().filename() != ICON_DIR_NAME)
            legacy.push_back(entry->path());
    }

    size_t removed = 0;
    for (const std::filesystem::path& path : legacy)
    {
        std::error_code failed;
        if (std::filesystem::remove_all(path, failed) > 0)
            removed++;
    }
    if (removed > 0)
        log::info("Trophy: removed {} legacy JSON cache entr(ies)", removed);
}

const char* TrophyManager::reasonName(Unanswered::Reason reason)
{
    switch (reason)
    {
        case Unanswered::Reason::signed_out: return "signed out";
        case Unanswered::Reason::sign_in_expired: return "sign-in expired";
        case Unanswered::Reason::store_access_lapsed: return "store access lapsed";
        case Unanswered::Reason::remote_play_access_missing: return "remote play access missing";
        case Unanswered::Reason::cancelled: return "cancelled";
        case Unanswered::Reason::rate_limited: return "rate limited";
        case Unanswered::Reason::unavailable: return "unavailable";
        case Unanswered::Reason::rejected: return "rejected";
        case Unanswered::Reason::malformed: return "malformed reply";
        case Unanswered::Reason::old_service_refused: return "old service refused";
    }
    return "unknown";
}

accounts::Error TrophyManager::failureOf(const Unanswered& cause)
{
    std::string message = cause.http_status != 0
        ? akira::text::format("{} (HTTP {})", reasonName(cause.reason), cause.http_status)
        : std::string(reasonName(cause.reason));

    switch (cause.reason)
    {
        case Unanswered::Reason::signed_out:
            return {accounts::Status::NotLinked, message};
        case Unanswered::Reason::sign_in_expired:
        case Unanswered::Reason::store_access_lapsed:
        case Unanswered::Reason::remote_play_access_missing:
            return {accounts::Status::SessionExpired, message};
        case Unanswered::Reason::rate_limited:
            return {accounts::Status::RateLimited, message};
        case Unanswered::Reason::unavailable:
            return {cause.http_status == 0 ? accounts::Status::Offline : accounts::Status::ServerError, message};
        case Unanswered::Reason::cancelled:
        case Unanswered::Reason::rejected:
        case Unanswered::Reason::malformed:
        case Unanswered::Reason::old_service_refused:
            break;
    }
    return {accounts::Status::ServerError, message};
}

template <typename Value>
void TrophyManager::deliverNotLinked(Answer<Value> done) const
{
    dispatcher.post([done = std::move(done)]() {
        if (done)
            done(std::unexpected(accounts::Error{accounts::Status::NotLinked, "PSN account not linked"}));
    });
}

void TrophyManager::preferLanguage(std::string_view language)
{
    trophies().prefer_language(language);
}

auto TrophyManager::trophies() -> trophies::Trophies&
{
    return core.chiaki().trophies();
}

auto TrophyManager::catalog() -> catalog::Catalog&
{
    return core.chiaki().catalog();
}

auto TrophyManager::requestFor(accounts::Accounts::User user) -> Request
{
    std::lock_guard<std::mutex> lock(mutex);
    return Request{std::move(user), generation, stopSource->token()};
}

auto TrophyManager::begin() -> std::optional<Request>
{
    accounts::Accounts* accounts = core.accounts();
    accounts::Accounts::User user = accounts ? accounts->activeUser() : nullptr;
    if (!user || !user->has_psn_account())
        return std::nullopt;
    return requestFor(std::move(user));
}

auto TrophyManager::current(const Request& request) const -> bool
{
    std::lock_guard<std::mutex> lock(mutex);
    return request.generation == generation;
}

template <typename Value>
void TrophyManager::deliver(const Request& request, std::expected<Value, accounts::Error> answer,
                            Answer<Value> done) const
{
    const uint64_t asked = request.generation;
    dispatcher.post([this, asked, answer = std::move(answer), done = std::move(done)]() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (asked != generation)
                return;
        }
        if (done)
            done(answer);
    });
}

template <typename Value>
void TrophyManager::deliverFailure(const Request& request, const Unanswered& cause, const char* what,
                                   Answer<Value> done) const
{
    if (cause.is_cancelled() || !current(request))
        return;

    accounts::Error error = failureOf(cause);
    log::error("Trophy: {} failed with {} ({})", what, accounts::statusName(error.status), error.message);
    deliver<Value>(request, std::unexpected(std::move(error)), std::move(done));
}

void TrophyManager::flushCache()
{
    if (auto request = begin())
        trophies().start_over(*request->user);
    art.clear(akira::art::Kind::trophy_icon);
    onActiveProfileChanged();
    log::info("Trophy: cache flushed");
}

void TrophyManager::onActiveProfileChanged()
{
    std::shared_ptr<platform::StopSource> previous;
    {
        std::lock_guard<std::mutex> lock(mutex);
        generation++;
        librarySavedAt = 0;
        forcedAt.clear();
        playedGames.clear();
        previous = std::exchange(stopSource, std::make_shared<platform::StopSource>());
    }
    static_cast<void>(previous->request_stop());
    log::info("Trophy: active profile changed, in-flight requests dropped");
}

int64_t TrophyManager::librarySavedAtSeconds() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return librarySavedAt;
}

accounts::ActionStatus TrophyManager::forceRefreshStatus(const std::string& scope)
{
    std::lock_guard<std::mutex> lock(mutex);

    auto entry = forcedAt.find(scope);
    if (entry == forcedAt.end() || entry->second <= 0)
        return {accounts::ActionState::Ready, 0};

    const int64_t now = nowSeconds();
    if (entry->second > now)
        entry->second = now;

    const int64_t readyAt = entry->second + static_cast<int64_t>(FORCE_REFRESH_COOLDOWN_MINUTES) * 60;
    if (readyAt <= now)
        return {accounts::ActionState::Ready, 0};

    return {accounts::ActionState::CoolingDown, static_cast<int>(readyAt - now)};
}

void TrophyManager::recordForcedRefresh(const std::string& scope)
{
    std::lock_guard<std::mutex> lock(mutex);
    forcedAt[scope] = nowSeconds();

    log::info("Trophy: force refresh of '{}' recorded, next available in {} min",
        scope, FORCE_REFRESH_COOLDOWN_MINUTES);
}

void TrophyManager::logLibrary(const std::vector<Title>& titles) const
{
    int logged = 0;

    for (const Title& title : titles)
    {
        if (logged >= LIBRARY_LOG_CAP)
        {
            log::info("Trophy library: {} further title(s) not logged",
                titles.size() - static_cast<size_t>(logged));
            break;
        }

        log::info("  [{}] {} '{}' {}% {}/{} (P{}/{} G{}/{} S{}/{} B{}/{}) groups={}({}) hidden={} v{}",
            logged, title.id.text(), title.name, title.progress,
            title.earned.total(), title.defined.total(),
            title.earned.platinum, title.defined.platinum,
            title.earned.gold, title.defined.gold,
            title.earned.silver, title.defined.silver,
            title.earned.bronze, title.defined.bronze,
            title.has_groups ? "yes" : "no", title.group_count,
            title.hidden ? "yes" : "no", title.set_version);

        logged++;
    }
}

void TrophyManager::fetchSummary(bool forceRefresh, Answer<Summary> done)
{
    std::optional<Request> pending = begin();
    if (!pending)
    {
        deliverNotLinked(std::move(done));
        return;
    }

    http.submit([this, request = std::move(*pending), forceRefresh, done](HttpSession&) {
        if (!current(request))
            return;
        if (forceRefresh)
            trophies().start_over(*request.user);

        auto summary = trophies().summary_of(*request.user, request.stop);
        if (!summary)
        {
            deliverFailure(request, summary.error(), "summary fetch", done);
            return;
        }

        log::info("Trophy summary: level {} tier {} progress {}% earned {} (P{} G{} S{} B{})",
            summary->level, summary->tier, summary->progress, summary->earned.total(),
            summary->earned.platinum, summary->earned.gold, summary->earned.silver, summary->earned.bronze);

        deliver<Summary>(request, std::move(summary).value(), done);
    });
}

void TrophyManager::fetchProfile(Answer<Profile> done)
{
    std::optional<Request> pending = begin();
    if (!pending)
    {
        deliverNotLinked(std::move(done));
        return;
    }

    http.submit([this, request = std::move(*pending), done](HttpSession&) {
        if (!current(request))
            return;

        auto profile = request.user->get_my_profile(request.stop);
        if (!profile)
        {
            deliverFailure(request, profile.error(), "profile fetch", done);
            return;
        }

        log::info("PSN profile: {} plus={} avatar={}", profile->online_id,
            profile->membership.is_ps_plus_member().value_or(false), profile->avatar_url.has_value());

        deliver<Profile>(request, std::move(profile).value(), done);
    });
}

void TrophyManager::fetchLibrary(bool forceRefresh, Answer<std::vector<Title>> done)
{
    std::optional<Request> pending = begin();
    if (!pending)
    {
        deliverNotLinked(std::move(done));
        return;
    }

    http.submit([this, request = std::move(*pending), forceRefresh, done](HttpSession&) {
        if (!current(request))
            return;
        if (forceRefresh)
            trophies().start_over(*request.user);

        auto titles = trophies().titles_of(*request.user, request.stop);
        if (!titles)
        {
            deliverFailure(request, titles.error(), "library fetch", done);
            return;
        }

        {
            std::lock_guard<std::mutex> lock(mutex);
            if (request.generation == generation)
                librarySavedAt = nowSeconds();
        }

        logLibrary(*titles);
        prefetchIcons(*titles);

        deliver<std::vector<Title>>(request, std::move(titles).value(), done);
    });
}

void TrophyManager::fetchTitleDetail(const Title& title, bool forceRefresh, Answer<TitleTrophies> done)
{
    std::optional<Request> pending = begin();
    if (!pending)
    {
        deliverNotLinked(std::move(done));
        return;
    }

    http.submit([this, request = std::move(*pending), title, forceRefresh, done](HttpSession&) {
        if (!current(request))
            return;
        if (forceRefresh)
            trophies().start_over(*request.user);

        auto detail = trophies().trophies_of(*request.user, title, request.stop);
        if (!detail)
        {
            deliverFailure(request, detail.error(), "detail fetch", done);
            return;
        }

        log::info("Trophy detail {}: {} trophies across {} group(s)",
            title.id.text(), detail->trophies.size(), detail->groups.size());

        deliver<TitleTrophies>(request, std::move(detail).value(), done);
    });
}

void TrophyManager::resolvePlayedGames(const std::vector<Title>& titles, std::function<void()> onUpdated)
{
    std::set<trophies::NpCommunicationId> wanted;
    for (const Title& title : titles)
        wanted.insert(title.id);

    std::optional<Request> pending = begin();
    if (!pending || wanted.empty())
        return;

    http.submit([this, request = std::move(*pending), wanted = std::move(wanted),
                                    onUpdated = std::move(onUpdated)](HttpSession&) mutable {
        if (!current(request))
            return;

        auto games = catalog().played_games(*request.user, request.stop);
        if (!games)
        {
            const catalog::PlayedGamesFailure& cause = games.error();
            if (!cause.is_cancelled() && current(request))
            {
                log::warning("Trophy: play history unavailable ({}, HTTP {})",
                    cause.cause() ? reasonName(cause.cause()->reason) : "catalog refused",
                    cause.http_status());
            }
            return;
        }

        const size_t asked = wanted.size();
        auto joined = joinPlayedGames(request, *games, std::move(wanted));
        const size_t resolved = joined.size();

        {
            std::lock_guard<std::mutex> lock(mutex);
            if (request.generation != generation)
                return;
            playedGames = std::move(joined);
        }

        log::info("Trophy: joined {} played game(s) to {} of {} trophy title(s)",
            games->size(), resolved, asked);

        const uint64_t generationAsked = request.generation;
        dispatcher.post([this, generationAsked, onUpdated = std::move(onUpdated)]() {
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (generationAsked != generation)
                    return;
            }
            if (onUpdated)
                onUpdated();
        });
    });
}

auto TrophyManager::joinPlayedGames(const Request& request, const std::vector<PlayedGame>& games,
    std::set<trophies::NpCommunicationId> wanted) -> std::map<trophies::NpCommunicationId, PlayedGame>
{
    std::map<trophies::NpCommunicationId, PlayedGame> joined;

    for (auto chunk : games | std::views::chunk(trophies::Trophies::titles_per_request))
    {
        if (wanted.empty())
            break;

        const auto releases = chunk
            | std::views::transform(&PlayedGame::title)
            | std::ranges::to<std::vector>();

        auto sets = trophies().titles_for(*request.user, releases, request.stop);
        if (!sets)
        {
            if (!sets.error().is_cancelled())
                log::warning("Trophy: title mapping failed ({})", reasonName(sets.error().reason));
            break;
        }

        for (const trophies::TitleSets& entry : *sets)
        {
            auto game = std::ranges::find(chunk, entry.title, &PlayedGame::title);
            if (game == chunk.end())
                continue;

            for (const trophies::NpCommunicationId& set : entry.sets)
            {
                if (wanted.erase(set) > 0)
                    joined.emplace(set, *game);
            }
        }
    }

    return joined;
}

auto TrophyManager::playedGameFor(const trophies::NpCommunicationId& title) const -> std::optional<PlayedGame>
{
    std::lock_guard<std::mutex> lock(mutex);
    auto entry = playedGames.find(title);
    if (entry == playedGames.end())
        return std::nullopt;
    return entry->second;
}

void TrophyManager::setSummaryObserver(Callback<Summary> observer)
{
    summaryObserver = std::move(observer);
}

void TrophyManager::setLibraryObserver(Callback<std::vector<Title>> observer)
{
    libraryObserver = std::move(observer);
}

void TrophyManager::startAutoRefresh()
{
    if (autoRefreshStarted)
        return;

    autoRefreshStarted = true;

    staleTimer = dispatcher.repeatEvery(std::chrono::minutes(STALE_CHECK_MINUTES), [this]() { runStaleCheck(); });

    log::info("Trophy: auto refresh checking every {} min", STALE_CHECK_MINUTES);
}

void TrophyManager::runStaleCheck()
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        const int64_t keptFor = std::chrono::duration_cast<std::chrono::seconds>(trophies::Trophies::kept_for).count();
        if (librarySavedAt == 0 || nowSeconds() - librarySavedAt < keptFor)
            return;
    }

    log::info("Trophy: titles passed the core's cache lifetime, refreshing in the background");

    fetchSummary(false, [this](const std::expected<Summary, accounts::Error>& summary) {
        if (!summary)
            log::warning("Trophy: background summary refresh failed [{}] {}",
                accounts::statusName(summary.error().status), summary.error().message);
        else if (summaryObserver)
            summaryObserver(*summary);
    });

    fetchLibrary(false, [this](const std::expected<std::vector<Title>, accounts::Error>& titles) {
        if (!titles)
            log::warning("Trophy: background library refresh failed [{}] {}",
                accounts::statusName(titles.error().status), titles.error().message);
        else if (libraryObserver)
            libraryObserver(*titles);
    });
}

void TrophyManager::prefetchIcons(const std::vector<Title>& titles)
{
    int queued = 0;
    int skipped = 0;

    for (const Title& title : titles)
    {
        if (title.icon_url.empty())
            continue;

        if (queued >= ICON_PREFETCH_CAP)
        {
            skipped++;
            continue;
        }

        queued++;
        art.fetch(akira::art::Address(title.icon_url, akira::art::Kind::trophy_icon), {});
    }

    if (skipped > 0)
    {
        log::info("Trophy: prefetching {} icon(s), {} beyond the cap left to load on scroll",
            queued, skipped);
    }
    else if (queued > 0)
    {
        log::info("Trophy: prefetching {} icon(s) into the disk cache", queued);
    }
}

}
