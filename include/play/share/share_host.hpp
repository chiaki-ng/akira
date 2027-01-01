#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <libchiaking/kakusan.hpp>
#include <libchiaking/play.hpp>

#include "play/share/door_keeper.hpp"
#include "play/share/environment.hpp"
#include "play/share/forwarded_ports.hpp"
#include "play/share/guest.hpp"
#include "play/share/reception.hpp"

namespace akira::play::share {

class ShareHost final : private Reception, private libchiaking::kakusan::SharedSessionObserver {
    struct Private {
        explicit Private() = default;
    };

public:
    enum class Failure { NotShareable, Door };

    static auto open(Environment environment, libchiaking::kakusan::Kakusan kakusan,
        std::shared_ptr<libchiaking::play::Session> session, const std::vector<libchiaking::platform::IpAddress>& places,
        std::uint16_t port = Datagram::port)
        -> std::expected<std::unique_ptr<ShareHost>, Failure>;

    ShareHost(Private, std::shared_ptr<libchiaking::play::Session> session);
    ~ShareHost() override;

    ShareHost(const ShareHost&) = delete;
    ShareHost& operator=(const ShareHost&) = delete;

    auto code() const -> std::string { return door->code(); }
    void findAddress() { door->findAddress(); }
    void call(const libchiaking::platform::SocketEndpoint& guest) { door->call(guest); }
    void hangUp() { door->hangUp(); }
    void usePorts(ForwardedPorts::List ports) { forwarded.set(std::move(ports)); }
    auto holepunch() const -> std::optional<Holepunch> { return door->holepunch(); }
    auto guests() const -> std::vector<GuestSummary>;
    [[nodiscard]] auto giveSeat(GuestId guest, const libchiaking::kakusan::GuestSeating& seating) -> bool;
    [[nodiscard]] auto reseat(GuestId guest, const libchiaking::kakusan::GuestSeating& seating) -> bool;
    auto sharesControls(GuestId guest) const -> bool;
    auto sharedControllerState() const -> std::optional<libchiaking::controllers::ControllerState>
    {
        return shared->shared_controller_state();
    }
    void remove(GuestId guest);

private:
    using SharedSession = libchiaking::kakusan::SharedSession;
    using Progress = libchiaking::kakusan::Progress;

    struct Guest {
        GuestId id{};
        libchiaking::kakusan::GuestId visit;
        Note note;
        Progress progress = Progress::waiting;
        std::optional<libchiaking::controllers::SeatNumber> seat;
        bool replied = false;
        bool verified = false;
        bool seating = false;
        bool moving = false;
    };

    static constexpr std::chrono::milliseconds goodbyeLimit{ 500 };

    [[nodiscard]] auto admit() -> std::expected<GuestId, Turned> override;
    void received(GuestId guest, const Note& note) override;
    auto noteFor(GuestId guest) const -> std::optional<Note> override;

    void on_event(SharedSession::Event event) override;
    void sayGoodbye();
    void changed(const libchiaking::kakusan::PlayerSummary& player);
    auto step(const Guest& guest) const -> GuestStep;
    auto named(GuestId id) -> Guest*;
    auto visiting(const libchiaking::kakusan::GuestId& visit) -> Guest*;

    std::shared_ptr<libchiaking::play::Session> session;
    mutable std::mutex mutex;
    std::condition_variable departed;
    std::vector<Guest> present;
    std::uint32_t nextId = 1;
    bool closing = false;
    ForwardedPorts forwarded;
    std::unique_ptr<SharedSession> shared;
    std::unique_ptr<DoorKeeper> door;
};

}
