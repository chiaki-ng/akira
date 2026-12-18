#ifndef AKIRA_PAIR_LISTENER_HPP
#define AKIRA_PAIR_LISTENER_HPP

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>

#include <libchiaking/play_types.hpp>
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
    std::optional<libchiaking::users::Npsso> npsso;
};

class PairListener {
public:
    using EventCallback = std::function<void(ListenerEvent)>;
    using ImportCallback = std::function<void(PairedCredentials)>;

    explicit PairListener(play::ChiakiCore& core);
    ~PairListener();

    void start(int port, libchiaking::AccessCode code, EventCallback onEvent, ImportCallback onImport);
    void stop();

    std::optional<libchiaking::AccessCode> generateCode();
    static std::string localIpv4();

    static constexpr int kMaxTries = 3;
    static constexpr int kWindowSeconds = 60;

private:
    static constexpr std::chrono::seconds kClientWindow{10};
    static constexpr std::chrono::milliseconds kReceiveSlice{250};

    void run(int port, const libchiaking::AccessCode& code, const libchiaking::platform::StopToken& stop);
    static bool receive(int fd, std::span<std::byte> into, const libchiaking::platform::StopToken& stop,
                        std::chrono::steady_clock::time_point deadline);

    play::ChiakiCore& core_;
    libchiaking::platform::Thread thread_;
    EventCallback onEvent_;
    ImportCallback onImport_;
};

}

#endif
