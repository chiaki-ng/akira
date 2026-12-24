#include "consoles/console_entry.hpp"

#include <utility>

namespace akira::consoles {

ConsoleEntry::ConsoleEntry(ConsoleFacts facts, bool linkTargetsExist, std::optional<ConsoleFacts> internet)
    : known(std::move(facts))
    , linkTargetsExist(linkTargetsExist)
    , internet(std::move(internet))
{
}

std::vector<ConsoleEntry::Route> ConsoleEntry::routes() const
{
    if (!internet)
        return { remote() ? Route::Internet : Route::Home };
    return { Route::Home, Route::Internet };
}

ConsoleEntry::Route ConsoleEntry::preferredRoute() const
{
    if (!internet)
        return routes().front();
    return known.discovered ? Route::Home : Route::Internet;
}

ConsoleEntry ConsoleEntry::over(Route route) const
{
    if (route == Route::Internet && internet)
        return ConsoleEntry(*internet, linkTargetsExist);
    return ConsoleEntry(known, linkTargetsExist);
}

auto ConsoleEntry::remoteName(std::string_view home) -> std::string
{
    return std::string(home) + std::string(remoteSuffix);
}

auto ConsoleEntry::ignorable(const ConsoleFacts& facts) -> bool
{
    return !facts.paired && facts.hardwareId && facts.type != HostType::Manual && facts.type != HostType::Remote;
}

std::string ConsoleEntry::displayName() const
{
    std::string name = known.name;
    if (remote() && name.length() > remoteSuffix.length() && name.ends_with(remoteSuffix))
        name.resize(name.length() - remoteSuffix.length());
    return name;
}

ConsoleEntry::Badge ConsoleEntry::badge() const
{
    switch (known.type) {
        case HostType::Remote: return Badge::Remote;
        case HostType::Manual: return Badge::Manual;
        case HostType::Auto: return Badge::Auto;
        default: return Badge::Local;
    }
}

ConsoleEntry::Status ConsoleEntry::status() const
{
    if (offersLink())
        return Status::Link;
    if (usesInternetPairing())
        return Status::Ready;
    if (offersRegistration())
        return Status::Register;
    if (known.standby() && known.paired)
        return Status::Standby;
    if ((known.paired && known.ready()) || (remote() && known.paired))
        return Status::Ready;
    return Status::Presence;
}

bool ConsoleEntry::dimmed() const
{
    return status() != Status::Ready;
}

std::optional<ConsoleEntry::Action> ConsoleEntry::primaryAction() const
{
    if (offersLink())
        return Action::Link;
    if (usesInternetPairing())
        return Action::Connect;
    if (offersRegistration())
        return Action::Register;
    if (known.standby() && known.paired && !remote())
        return Action::Wake;
    if (known.paired)
        return Action::Connect;
    return std::nullopt;
}

std::vector<ConsoleEntry::Option> ConsoleEntry::options() const
{
    std::vector<Option> offered;
    if (known.paired && !remote())
        offered.push_back(Option::ConsolePin);
    offered.push_back(known.hasAddress ? Option::SetAddress : Option::AddAddress);
    if (known.paired)
        offered.push_back(Option::TakionVersion);
    if (known.paired || (known.type == HostType::Manual && !known.addedElsewhere))
        offered.push_back(Option::Delete);
    if (ignorable(known))
        offered.push_back(Option::Ignore);
    return offered;
}

bool ConsoleEntry::offersLink() const
{
    return remote() && known.needsLink && (linkTargetsExist || !known.canPairOverInternet);
}

bool ConsoleEntry::offersRegistration() const
{
    return !known.paired && (known.discovered || known.canPairOverInternet);
}

}
