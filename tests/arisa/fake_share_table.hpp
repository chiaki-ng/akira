#pragma once

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "play/share/share_door.hpp"
#include "play/share/share_table.hpp"

namespace tests {

class FakeShareDoor final : public akira::play::share::ShareDoor {
public:
    auto lastHost() const -> std::string override { return "192.168.20.31"; }
    void join(akira::play::share::Invitation invitation) override { joined.push_back(std::move(invitation)); }

    std::vector<akira::play::share::Invitation> joined;
};

class FakeShareTable final : public akira::play::share::ShareTable {
public:
    using SeatNumber = libchiaking::controllers::SeatNumber;
    using GuestId = akira::play::share::GuestId;
    using ProfileId = akira::accounts::ProfileId;

    auto phase() const -> Phase override { return stage; }
    auto hosting() const -> std::optional<Hosting> override
    {
        return stage == Phase::Open ? std::optional(open) : std::nullopt;
    }
    void start() override { stage = accept ? Phase::Open : Phase::Failed; }
    void stop() override
    {
        stage = Phase::Idle;
        listed.clear();
    }
    void settle() override { ++settled; }
    void findAddress() override { open.holepunch.emplace(); }
    auto call(const std::string& guestAddress) -> bool override
    {
        called.push_back(guestAddress);
        return accept;
    }
    void hangUp() override
    {
        if (open.holepunch)
            open.holepunch->call = akira::play::share::Holepunch::Call::None;
    }
    void openPort() override { open.port = Port::Asking; }

    auto ps5() const -> bool override { return console5; }
    auto guests() const -> std::vector<akira::play::share::GuestSummary> override { return listed; }
    auto profileChoices() const -> std::vector<akira::play::CouchProfileChoice> override { return choices; }
    auto maskedName(const std::string& name) const -> std::string override { return name; }
    auto giveSeat(GuestId guest, std::optional<ProfileId> profile) -> bool override
    {
        given.emplace_back(guest, profile);
        if (accept)
        {
            listed.front().seat = SeatNumber::create(1);
            listed.front().step = akira::play::share::GuestStep::Playing;
        }
        return accept;
    }
    auto giveSharedControls(GuestId guest) -> bool override
    {
        sharing.push_back(guest);
        if (accept)
        {
            listed.front().seat = SeatNumber::first();
            listed.front().step = akira::play::share::GuestStep::Playing;
        }
        return accept;
    }
    void remove(GuestId guest) override { std::erase_if(listed, [guest](const auto& each) { return each.id == guest; }); }

    Phase stage = Phase::Idle;
    Hosting open{ .code = "ABCD-EFGH", .network = "192.168.1.20" };
    std::vector<std::string> called;
    std::vector<akira::play::share::GuestSummary> listed;
    std::vector<akira::play::CouchProfileChoice> choices;
    std::vector<std::pair<GuestId, std::optional<ProfileId>>> given;
    std::vector<GuestId> sharing;
    bool console5 = true;
    bool accept = true;
    int settled = 0;
};

}
