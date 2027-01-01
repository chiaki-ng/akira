#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <libchiaking/kakusan.hpp>
#include <libchiaking/play.hpp>

#include "app/ui_dispatcher.hpp"
#include "play/couch_seat.hpp"
#include "play/stream_link.hpp"

namespace akira::consoles {
class Host;
}

namespace akira::play {

class ChiakiCore;
class Session;

}
namespace akira::accounts {
class AccountSettings;
}

namespace akira::platform {
class PlatformFactory;
}

namespace akira::play {

class ConnectionListener {
public:
    virtual ~ConnectionListener() = default;

    virtual void onConnectProgress(const libchiaking::play::ConnectProgress& progress) = 0;
    virtual void onPlaying() = 0;
    virtual void onEnded(const libchiaking::play::Outcome& outcome) = 0;
    virtual void onRefused(const libchiaking::play::StartRefusal& refusal) = 0;
    virtual void onLoginPinNeeded(bool previousWasWrong) = 0;
    virtual void onSeatPasscodeNeeded(libchiaking::controllers::SeatNumber seat, bool retry) = 0;
    virtual void onSeatRefused(libchiaking::controllers::SeatNumber seat,
        const libchiaking::play::SeatRefusal& refusal) = 0;
    virtual void onSeatDropped(libchiaking::controllers::SeatNumber seat) = 0;
};

class Connection final : public StreamLink, private libchiaking::media::MediaSink, private libchiaking::play::SessionEvents {
public:
    using Started = libchiaking::Expected<std::shared_ptr<libchiaking::play::Session>, libchiaking::play::StartRefusal>;
    using Starter = std::function<Started(libchiaking::media::MediaSink&, libchiaking::play::SessionEvents&,
                                          const libchiaking::platform::StopToken&)>;

    using SharedInput = std::function<std::optional<libchiaking::controllers::ControllerState>()>;

    static constexpr uint8_t seatCount = libchiaking::controllers::SeatNumber::count;

    Connection(Session& media, std::weak_ptr<ConnectionListener> listener, bool ps5,
               akira::platform::PlatformFactory& platform, const accounts::AccountSettings& accounts,
               app::UiDispatcher& dispatcher, ChiakiCore& core);
    ~Connection() override;

    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    static auto consoleStarter(std::shared_ptr<libchiaking::consoles::Console> console,
                               std::shared_ptr<libchiaking::users::PsUser> player,
                               libchiaking::play::Preferences preferences,
                               libchiaking::consoles::Route route) -> Starter;

    [[nodiscard]] bool open(Starter starter);

    auto state() const -> std::optional<libchiaking::play::SessionState>;
    bool submitLoginPin(libchiaking::AccessCode pin);
    void leave(bool restConsole) override;
    void setInputSuppressed(bool suppressed) override;
    void setSharedInput(SharedInput input);
    auto streaming() const -> bool override;
    auto running() const -> std::shared_ptr<libchiaking::play::Session> { return session(); }

    bool addPlayer(libchiaking::controllers::SeatNumber seat, std::optional<accounts::ProfileId> profileId);
    [[nodiscard]] auto holdGuestSeat(std::optional<accounts::ProfileId> profileId)
        -> std::optional<libchiaking::kakusan::GuestSeating>;
    auto sharedControlsSeating() const -> libchiaking::kakusan::GuestSeating;
    void guestSeated(libchiaking::controllers::SeatNumber seat);
    void releaseGuestSeat(libchiaking::controllers::SeatNumber seat);
    void removePlayer(libchiaking::controllers::SeatNumber seat);
    void sendSeatPasscode(libchiaking::controllers::SeatNumber seat, libchiaking::AccessCode passcode);
    auto couchSeat(libchiaking::controllers::SeatNumber seat) const -> const CouchSeat&;
    bool couchSlotAvailable() const;
    bool seatPlaying(libchiaking::controllers::SeatNumber seat) const;
    auto couchProfileChoices(libchiaking::controllers::SeatNumber seat) const -> std::vector<CouchProfileChoice>;
    auto guestProfileChoices() const -> std::vector<CouchProfileChoice>;

private:
    [[nodiscard]] auto entryFor(std::optional<accounts::ProfileId> profileId) const -> std::optional<CouchSeat>;
    auto controllerKind() const -> libchiaking::controllers::ControllerKind;
    void vacate(libchiaking::controllers::SeatNumber seat);
    auto profilesExcept(std::optional<libchiaking::controllers::SeatNumber> seat) const -> std::vector<CouchProfileChoice>;
    void askPasscodeAgain(libchiaking::controllers::SeatNumber seat);
    void run(const libchiaking::platform::StopToken& stop);
    void feed(libchiaking::play::Session& active, const libchiaking::platform::StopToken& stop);
    void sendInput(libchiaking::play::Session& active);
    auto firstSeatState() const -> libchiaking::controllers::ControllerState;
    static void drainJournal(const libchiaking::play::Session& active);
    static constexpr std::chrono::microseconds journalDrainPeriod{250000};
    auto session() const -> std::shared_ptr<libchiaking::play::Session>;
    void post(std::function<void(Connection&, ConnectionListener&)> work);
    void routeCouchFeedback(const libchiaking::controllers::ControllerFeedback& feedback);

    void on_stream_description(const libchiaking::media::StreamDescription& description) override;
    auto on_video(const libchiaking::media::VideoUnit& unit) -> libchiaking::media::VideoResult override;
    void on_video_gap() override;
    auto on_audio(const libchiaking::media::AudioUnit& unit) -> libchiaking::media::AudioResult override;
    void on_feedback(const libchiaking::controllers::ControllerFeedback& feedback) override;
    auto decoder_name() const -> std::string_view override;

    void on_state(libchiaking::play::SessionState state) override;
    void on_ended(const libchiaking::play::Outcome& outcome) override;
    void on_connect_progress(const libchiaking::play::ConnectProgress& progress) override;
    void on_login_pin_needed(bool previousWasWrong) override;
    void on_seat_passcode_needed(libchiaking::controllers::SeatNumber seat, bool retry) override;
    void on_seat_joined(libchiaking::controllers::SeatNumber seat, libchiaking::controllers::SeatLight light) override;
    void on_seat_left(libchiaking::controllers::SeatNumber seat) override;
    void on_seat_refused(const libchiaking::play::SeatRefusal& refusal) override;

    Session& media;
    std::weak_ptr<ConnectionListener> listener;
    std::shared_ptr<const bool> alive = std::make_shared<const bool>(true);
    const std::weak_ptr<const bool> aliveToken = alive;
    const bool ps5;
    akira::platform::PlatformFactory& platform;
    const accounts::AccountSettings& accounts;
    app::UiDispatcher& dispatcher;
    ChiakiCore& core;

    mutable std::mutex sessionMutex;
    std::shared_ptr<libchiaking::play::Session> active;
    std::atomic<bool> inputSuppressed{false};
    mutable std::mutex sharedInputMutex;
    SharedInput sharedInput;

    std::array<libchiaking::controllers::ControllerInput, seatCount> inputs{};
    uint8_t couchPadCount = 1;
    bool streamShown = false;

    std::array<CouchSeat, seatCount> seats{};

    libchiaking::platform::Thread worker;
};

}
