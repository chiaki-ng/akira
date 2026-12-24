#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "app/strings.hpp"
#include "play/couch_table.hpp"

namespace akira::play {

class SeatBoard {
public:
    enum class Tone { Neutral, Ready, Waiting, Failed };
    enum class Action { None, ChooseProfile, Retry, Invite };

    struct Row {
        libchiaking::controllers::SeatNumber slot;
        int player = 1;
        std::string device;
        std::string status;
        Tone tone = Tone::Neutral;
        Action action = Action::None;
        std::optional<PadId> pad;
        bool open = false;

        friend bool operator==(const Row&, const Row&) = default;
    };

    struct Candidate {
        PadId pad{};
        std::string label;

        friend bool operator==(const Candidate&, const Candidate&) = default;
    };

    SeatBoard(const CouchTable& table, const app::Strings& strings);

    auto rows() const -> std::vector<Row>;
    auto candidates() const -> std::vector<Candidate>;
    auto seated() const -> int;
    auto full() const -> bool;
    auto lowestOpen() const -> std::optional<libchiaking::controllers::SeatNumber>;

    static auto needsAnotherAccount(const CouchSeat& seat) -> bool;
    static auto tone(SeatPhase phase) -> Tone;
    static auto status(const app::Strings& strings, int player, const CouchSeat& seat) -> std::string;

private:
    struct Seated {
        PadId pad{};
        libchiaking::controllers::SeatNumber slot;
        std::string label;
    };

    static auto failure(const app::Strings& strings, const CouchSeat& seat) -> std::string;
    auto guestAt(libchiaking::controllers::SeatNumber slot) const -> bool;
    auto withAccount(const std::string& text, libchiaking::controllers::SeatNumber slot) const -> std::string;
    auto taken(libchiaking::controllers::SeatNumber slot) const -> bool;
    auto hasProfiles(libchiaking::controllers::SeatNumber slot) const -> bool;
    static auto addedSeats() -> std::vector<libchiaking::controllers::SeatNumber>;

    const CouchTable* table;
    const app::Strings* strings;
    std::vector<CouchTable::Pad> pads;
    std::vector<Seated> roster;
    std::string primaryLabel;
};

}
