#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <arisa/composition/observable.hpp>

#include "app/strings.hpp"
#include "play/couch_table.hpp"
#include "play/pad_choice.hpp"
#include "play/seat_board.hpp"

namespace akira::play::ui {

class Couch {
public:
    using Clock = PadChoice::Clock;

    enum class Mode { Roster, Claiming, ChoosingProfile };
    enum class Pick { Chosen, Default, Cancelled };
    enum class Arrival { AddPlayer, NotNow, Dismissed };

    struct Profile {
        accounts::ProfileId id;
        std::string label;

        friend bool operator==(const Profile&, const Profile&) = default;
    };

    struct Picker {
        std::vector<CouchTable::Pad> pads;
        std::optional<std::size_t> selected;

        friend bool operator==(const Picker&, const Picker&) = default;
    };

    struct Passcode {
        libchiaking::controllers::SeatNumber slot;
        bool retry = false;

        friend bool operator==(const Passcode&, const Passcode&) = default;
    };

    struct View {
        Mode mode = Mode::Roster;
        std::vector<SeatBoard::Row> rows;
        std::vector<SeatBoard::Candidate> candidates;
        std::vector<Profile> profiles;
        int seated = 1;
        bool full = false;
        int claimPercent = 0;
        libchiaking::controllers::SeatNumber profileSlot;
        bool rejected = false;
        std::optional<Picker> picker;
        bool arrival = false;
        std::optional<Passcode> passcode;

        friend bool operator==(const View&, const View&) = default;
    };

    using Picked = std::function<void(Pick, std::optional<PadId>)>;
    using Answered = std::function<void(Arrival)>;
    using Closed = std::function<void()>;

    Couch(CouchTable& table, const app::Strings& strings);

    auto view() const -> const ::arisa::composition::Observable<View>& { return state; }
    auto table() const -> CouchTable& { return *seats; }

    void refresh();
    void tick(PadChoice::Clock::time_point now);
    void close();
    void reset();
    [[nodiscard]] auto back() -> bool;

    void invite();
    void claim();
    void chooseProfile(libchiaking::controllers::SeatNumber slot, bool retry);
    void selectProfile(accounts::ProfileId profile);
    void joined(PadId pad, libchiaking::controllers::SeatNumber slot);
    void leave(PadId pad);
    void retry(libchiaking::controllers::SeatNumber slot);

    void askPad(std::vector<CouchTable::Pad> pads, PadChoice::Clock::time_point now, Picked picked);
    void acceptPad();
    void cancelPad();

    void arrived(Answered answered);
    void answerArrival(Arrival answer);

    void askPasscode(libchiaking::controllers::SeatNumber slot, bool retry, Closed closed);
    void submitPasscode(libchiaking::AccessCode passcode);
    void cancelPasscode();

private:
    void stopClaim();
    void resetModes();
    void finishPick(Pick pick, std::optional<PadId> pad);

    CouchTable* seats;
    const app::Strings* strings;
    ::arisa::composition::Observable<View> state;
    std::optional<PadChoice> choice;
    Picked picked;
    Answered answered;
    Closed passcodeClosed;
    PadChoice::Clock::time_point lastRefresh{};
    bool profileRetry = false;
    std::optional<accounts::ProfileId> pendingProfile;
};

}
