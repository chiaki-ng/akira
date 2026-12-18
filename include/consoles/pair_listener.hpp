#ifndef AKIRA_PAIR_LISTENER_HPP
#define AKIRA_PAIR_LISTENER_HPP

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include <libchiaking/users_types.hpp>

#include <libchiaking/platform/platform.hpp>

namespace akira::play {
class ChiakiCore;
}

namespace akira::consoles {

enum class ListenerEvent {
    Listening,
    ClientConnected,
    Imported,
    BadCode,
    LockedOut,
    TimedOut,
    Error,
};

struct PairedCredentials {
    std::string duid;
    std::optional<libchiaking::AccountId> account;
    std::string onlineId;
    std::string accessToken;
    std::string refreshToken;
    int expiresIn = 0;
    int64_t expiresAt = 0;
    bool isExpired = false;
    std::string npsso;
    bool hasMobile = false;
    std::string mobileAccessToken;
    std::string mobileRefreshToken;
    int64_t mobileExpiresAt = 0;
};

class PairListener {
public:
    using EventCallback = std::function<void(ListenerEvent)>;
    using ImportCallback = std::function<void(const PairedCredentials&)>;

    explicit PairListener(play::ChiakiCore& core);
    ~PairListener();

    void start(int port, const std::string& code, EventCallback onEvent, ImportCallback onImport);
    void stop();

    std::string generateCode();
    static std::string localIpv4();

    static constexpr int kMaxTries = 3;
    static constexpr int kWindowSeconds = 60;

private:
    void run(int port, const std::string& code, const libchiaking::platform::StopToken& stop);

    play::ChiakiCore& core_;
    libchiaking::platform::Thread thread_;
    EventCallback onEvent_;
    ImportCallback onImport_;
};

}

#endif
