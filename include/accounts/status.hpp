#ifndef AKIRA_PSN_STATUS_HPP
#define AKIRA_PSN_STATUS_HPP

#include <string>

namespace akira::accounts {

enum class Status {
    NotLinked,
    SessionExpired,
    Offline,
    RateLimited,
    ServerError
};

inline const char* statusName(Status status)
{
    switch (status)
    {
        case Status::NotLinked: return "NotLinked";
        case Status::SessionExpired: return "SessionExpired";
        case Status::Offline: return "Offline";
        case Status::RateLimited: return "RateLimited";
        case Status::ServerError: return "ServerError";
    }
    return "Unknown";
}

struct Error {
    Status status = Status::ServerError;
    std::string message;
};

} // namespace akira::accounts

#endif // AKIRA_PSN_STATUS_HPP
