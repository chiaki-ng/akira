#pragma once

#include <expected>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/services.hpp"
#include "network/router_ports.hpp"
#include "play/share/share_host.hpp"
#include "play/share/share_table.hpp"
#include "play/share/environment.hpp"

namespace akira::play {
class Connection;
}

namespace akira::app::arisa {

class ShareBridge final : public play::share::ShareTable {
public:
    explicit ShareBridge(Services& services);
    ~ShareBridge() override;

    ShareBridge(const ShareBridge&) = delete;
    ShareBridge& operator=(const ShareBridge&) = delete;

    static auto guestEnvironment(Services& services, const libchiaking::platform::IpAddress& host) -> play::share::Environment;

    void attach(std::weak_ptr<play::Connection> connection, bool ps5);
    void detach();
    void dismiss(libchiaking::controllers::SeatNumber seat);

    auto phase() const -> Phase override;
    auto hosting() const -> std::optional<Hosting> override;
    void start() override;
    void stop() override;
    void settle() override;
    void findAddress() override;
    [[nodiscard]] auto call(const std::string& guestAddress) -> bool override;
    void hangUp() override;
    void openPort() override;

    auto ps5() const -> bool override { return console5; }
    auto guests() const -> std::vector<play::share::GuestSummary> override;
    auto profileChoices() const -> std::vector<play::CouchProfileChoice> override;
    auto maskedName(const std::string& name) const -> std::string override;
    [[nodiscard]] auto giveSeat(play::share::GuestId guest, std::optional<accounts::ProfileId> profile) -> bool override;
    [[nodiscard]] auto giveSharedControls(play::share::GuestId guest) -> bool override;
    void remove(play::share::GuestId guest) override;

private:
    using Opened = std::expected<std::unique_ptr<play::share::ShareHost>, play::share::ShareHost::Failure>;

    static auto environment(Services& services) -> play::share::Environment;
    static auto addressServers() -> std::vector<std::string>;
    static auto finished(const std::future<Opened>& opening) -> bool;

    auto places() const -> std::vector<libchiaking::platform::IpAddress>;
    void takeOpened();
    [[nodiscard]] auto place(play::share::GuestId guest, const libchiaking::kakusan::GuestSeating& seating) -> bool;
    void forwardPorts();
    auto manualAddress() const -> std::optional<libchiaking::platform::IpAddress>;

    Services& services;
    std::unique_ptr<play::share::ShareHost> host;
    std::unique_ptr<network::RouterPorts> routerPorts;
    std::future<Opened> opening;
    std::vector<std::future<Opened>> abandoned;
    std::string localAddress;
    std::string tunnelAddress;
    bool failed = false;
    std::weak_ptr<play::Connection> session;
    std::map<play::share::GuestId, libchiaking::controllers::SeatNumber> held;
    bool console5 = false;
};

}
