#pragma once

#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <arisa/composition/observable.hpp>

#include "app/strings.hpp"
#include "play/share/share_table.hpp"
#include "play/seat_board.hpp"

namespace akira::play::ui {

class ShareModel {
public:
    enum class Failure { Start, Seat, GuestAddress };
    enum class Way { None, Holepunch, Port };

    struct Row {
        share::GuestId guest{};
        std::string status;
        SeatBoard::Tone tone = SeatBoard::Tone::Neutral;
        bool waiting = false;
        bool playing = false;
        bool sharedControls = false;

        friend bool operator==(const Row&, const Row&) = default;
    };

    struct Profile {
        accounts::ProfileId id;
        std::string label;

        friend bool operator==(const Profile&, const Profile&) = default;
    };

    struct View {
        share::ShareTable::Phase phase = share::ShareTable::Phase::Idle;
        std::optional<share::ShareTable::Hosting> hosting;
        std::vector<Row> rows;
        std::optional<share::GuestId> choosing;
        std::vector<Profile> profiles;
        std::optional<Failure> failure;
        Way way = Way::None;

        friend bool operator==(const View&, const View&) = default;
    };

    ShareModel(share::ShareTable& table, const app::Strings& strings);

    auto view() const -> const ::arisa::composition::Observable<View>& { return state; }

    void start();
    void stop();
    void tick();
    void useHolepunch();
    void usePort();
    void call(const std::string& address, const std::string& port);
    void hangUp();
    void giveSeat(share::GuestId guest);
    void chooseProfile(accounts::ProfileId profile);
    void giveSharedControls(share::GuestId guest);
    void chooseSharedControls();
    void remove(share::GuestId guest);
    [[nodiscard]] auto takeArrival() -> bool { return std::exchange(arrival, false); }
    [[nodiscard]] auto back() -> bool;

private:
    void refresh();
    void outcome(bool succeeded, Failure otherwise);
    auto row(const share::GuestSummary& guest) const -> Row;

    share::ShareTable* table;
    const app::Strings* strings;
    ::arisa::composition::Observable<View> state;
    std::set<share::GuestId> greeted;
    bool arrival = false;
};

}
