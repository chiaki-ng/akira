#pragma once

#include <optional>
#include <string>
#include <vector>

#include "accounts/profile_id.hpp"
#include "play/share/guest.hpp"
#include "play/share/holepunch.hpp"
#include "play/couch_seat.hpp"

namespace akira::play::share {

class ShareTable {
public:
    enum class Phase { Idle, Opening, Open, Failed };
    enum class Port { Unused, Asking, Open, Closed, SharedAddress };

    struct Hosting {
        std::string code;
        std::string network;
        std::string tunnel;
        std::optional<Holepunch> holepunch;
        Port port = Port::Unused;
        std::string address;

        friend bool operator==(const Hosting&, const Hosting&) = default;
    };

    virtual ~ShareTable() = default;

    virtual auto phase() const -> Phase = 0;
    virtual auto hosting() const -> std::optional<Hosting> = 0;
    virtual void start() = 0;
    virtual void stop() = 0;
    virtual void settle() = 0;
    virtual void findAddress() = 0;
    [[nodiscard]] virtual auto call(const std::string& guestAddress) -> bool = 0;
    virtual void hangUp() = 0;
    virtual void openPort() = 0;

    virtual auto ps5() const -> bool = 0;
    virtual auto guests() const -> std::vector<GuestSummary> = 0;
    virtual auto profileChoices() const -> std::vector<CouchProfileChoice> = 0;
    virtual auto maskedName(const std::string& name) const -> std::string = 0;
    [[nodiscard]] virtual auto giveSeat(GuestId guest, std::optional<accounts::ProfileId> profile) -> bool = 0;
    [[nodiscard]] virtual auto giveSharedControls(GuestId guest) -> bool = 0;
    virtual void remove(GuestId guest) = 0;
};

}
