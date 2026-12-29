#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <arisa/composition/element.hpp>
#include <arisa/runtime/application.hpp>
#include <arisa/runtime/input_block.hpp>
#include <arisa/runtime/input_passthrough.hpp>
#include <arisa/runtime/overlay_handle.hpp>

#include "app/arisa/stream_hud.hpp"
#include "app/arisa/stream_stage.hpp"
#include "app/background_work.hpp"
#include "app/services.hpp"
#include "app/ui_window.hpp"
#include "consoles/discovery_gate.hpp"
#include "consoles/ui/console_starter.hpp"
#include "log/log.hpp"
#include "log/log_tail.hpp"
#include "play/connect_flow.hpp"
#include "play/connection.hpp"
#include "play/share/share_door.hpp"
#include "play/share/share_guest.hpp"
#include "play/share/invitation.hpp"
#include "play/session_ending.hpp"
#include "play/stream_launcher.hpp"
#include "play/ui/connecting_screen.hpp"
#include "play/couch_table.hpp"
#include "play/menu_hold.hpp"
#include "play/diagnostics_report.hpp"
#include "play/stream_controls.hpp"
#include "play/stream_link.hpp"
#include "play/ui/share_model.hpp"
#include "play/ui/couch.hpp"
#include "play/ui/mapping.hpp"
#include "play/ui/stream_commands.hpp"
#include "settings/ui/control_options.hpp"
#include "settings/ui/picture_options.hpp"
#include "settings/ui/sound_options.hpp"

namespace akira::consoles {
class Host;
}

namespace akira::app {
class Notifier;
}

namespace akira::app::arisa {

class ShareBridge;
class CouchBridge;
class ShellModel;
class Window;

class StreamDriver final : public play::ConnectionListener,
                           public play::share::ShareGuestListener,
                           public play::share::ShareDoor,
                           public play::ui::StreamCommands,
                           public consoles::ui::ConsoleStarter,
                           public std::enable_shared_from_this<StreamDriver> {
public:
    struct Couch {
        CouchBridge* table = nullptr;
        play::ui::Couch* model = nullptr;
    };

    struct ShareModel {
        ShareBridge* table;
        play::ui::ShareModel* model;
    };

    StreamDriver(Services& services, StreamStage& stage, Window& window, ShellModel& model, Notifier& notifier, settings::ui::ControlOptions& controlOptions, settings::ui::PictureOptions& picture,
        settings::ui::SoundOptions& sound, play::ui::Mapping& mapping, Couch couch, ShareModel share, std::function<void()> ended);
    ~StreamDriver() override;

    StreamDriver(const StreamDriver&) = delete;
    StreamDriver& operator=(const StreamDriver&) = delete;

    void watchFocus();
    void start(consoles::Host& host) override;
    auto lastHost() const -> std::string override;
    void join(play::share::Invitation invitation) override;
    void prepare(const consoles::Host& target, std::string activity) override;
    bool prepared(const consoles::Host& target) const override;
    void tick();
    void padArrived(play::PadId pad);
    auto active() const -> bool { return link != nullptr; }

    void cancel() override;
    void reconnect() override;
    void restart() override;
    void resume() override;
    void leave(bool rest) override;
    void goHome() override;
    void resetMotion() override;
    void tuneColour(play::ColourAdjustments colour) override;
    void tuneVolume(play::Volume volume) override;
    void showDiagnostics(play::DiagnosticsAppearance appearance) override;
    auto diagnostics() -> play::DiagnosticsReport override;
    void submitLoginPin(libchiaking::AccessCode pin) override;
    void cancelLoginPin() override;

    void onHostSilent(const std::string& address) override;
    void onHostReached() override;
    void onSeatAwaited() override;
    void onHostStream(const play::share::HostStream& stream) override;
    void onHostGone(play::share::GuestFlow::Ending ending) override;

    void onConnectProgress(const libchiaking::play::ConnectProgress& progress) override;
    void onPlaying() override;
    void onEnded(const libchiaking::play::Outcome& outcome) override;
    void onRefused(const libchiaking::play::StartRefusal& refusal) override;
    void onLoginPinNeeded(bool previousWasWrong) override;
    void onSeatPasscodeNeeded(libchiaking::controllers::SeatNumber seat, bool retry) override;
    void onSeatRefused(libchiaking::controllers::SeatNumber seat, const libchiaking::play::SeatRefusal& refusal) override;
    void onSeatDropped(libchiaking::controllers::SeatNumber seat) override;

private:
    using Clock = std::chrono::steady_clock;

    static constexpr std::size_t connectLogLines = 100;

    void begin(consoles::Host& host);
    void askAboutFileLogging(consoles::Host& host);
    void fileLoggingAnswered(bool turnOff);
    void askLoginPin(bool retry);
    void followConnectLog(const consoles::Host& host);
    void stopConnectLog();
    auto connectingProgress() const -> play::ui::ConnectingScreen::Progress;
    void open(consoles::Host& host, libchiaking::play::ConsoleHandover handover);
    [[nodiscard]] auto prepareController() -> bool;
    void finishPadChoice();
    void padChosen(play::ui::Couch::Pick pick, std::optional<play::PadId> pad);
    void showPicker(play::ui::Couch::Picked picked);
    void closePicker();
    void arrivalAnswered(play::ui::Couch::Arrival answer);
    void passcodeClosed();
    void pauseForUi();
    void resumeAfterUi();
    auto couchVisible() const -> bool;
    auto modal(::arisa::composition::Element content) -> ::arisa::runtime::OverlayHandle;
    void enterVideo();
    void followStage();
    void followMenu();
    void openDock(std::optional<play::StreamControls::Control> opening = std::nullopt);
    void closeDock();
    void focusChanged(bool focused);
    static auto overlayMode(play::DiagnosticsAppearance::Level level) -> play::StatsOverlayMode;
    void stop();
    void endHosting();
    enum class GuestWait { Host, Reply, Seat };

    static auto endingKey(play::share::GuestFlow::Ending ending) -> const char*;
    static auto guestWaitKey(GuestWait wait) -> const char*;
    void endAttempt();
    auto offersRest() const -> bool;
    void askRest();
    void finishLeave(bool rest);
    static auto failureKey(play::StreamLauncher::Failure failure) -> const char*;
    void fail(const std::string& text, bool reconnect);

    Services& services;
    StreamStage& stage;
    Window& window;
    ShellModel& model;
    settings::ui::ControlOptions& controlOptions;
    settings::ui::PictureOptions& picture;
    settings::ui::SoundOptions& sound;
    play::ui::Mapping& mapping;
    Couch couch;
    ShareModel share;
    Notifier& notifier;
    std::function<void()> ended;
    StreamHud hud;
    play::StreamControls controls;
    play::MenuHold menuHold;
    play::ConnectFlow flow;
    std::shared_ptr<play::StreamLink> link;
    std::shared_ptr<play::Connection> connection;
    std::shared_ptr<play::share::ShareGuest> guest;
    GuestWait guestWait = GuestWait::Host;
    std::string ownAddress;
    std::optional<play::share::Invitation> invitation;
    std::optional<BackgroundWork::Pause> backgroundPause;
    std::optional<consoles::DiscoveryGate::Hold> discoveryHold;
    std::optional<libchiaking::AccessCode> typedPin;
    consoles::Host* host = nullptr;
    std::string lastConsole;
    std::optional<std::string> preparing;
    enum class Video { off, starting, shown };

    Video video = Video::off;
    bool sessionStarted = false;
    bool controllerReady = false;
    consoles::Host* pending = nullptr;
    consoles::Host* asking = nullptr;
    bool loginPinEntered = false;
    std::optional<log::LogTail> connectLog;
    std::optional<log::Log::Subscription> connectLogFollow;
    bool arrivalDock = false;
    bool pausedForPasscode = false;
    std::unique_ptr<UiWindow::FocusWatch> focusWatch;
    std::optional<::arisa::runtime::InputBlock> padsOwned;
    std::optional<::arisa::runtime::OverlayHandle> dock;
    std::optional<::arisa::runtime::InputPassthrough> dockInput;
    std::optional<::arisa::runtime::InputPassthrough> pickerInput;
    std::optional<::arisa::runtime::OverlayHandle> confirmLeave;
    std::optional<::arisa::runtime::OverlayHandle> picker;
    std::optional<::arisa::runtime::OverlayHandle> prompt;
    std::optional<::arisa::runtime::OverlayHandle> passcode;
    std::optional<::arisa::runtime::OverlayHandle> fileLogQuestion;
    std::optional<::arisa::runtime::OverlayHandle> loginPin;
};

}
