#include "app/arisa/stream_driver.hpp"

#include <arisa/components/glass_panel.hpp>
#include <arisa/components/panel_radius.hpp>
#include <arisa/components/text.hpp>
#include <arisa/components/vstack.hpp>
#include <arisa/composition/overlay_layer.hpp>
#include <arisa/theme/colour_value.hpp>
#include <arisa/theme/space.hpp>
#include <arisa/theme/typography.hpp>
#include <arisa/motion/transition.hpp>
#include <arisa/provider/input/buttons.hpp>
#include <arisa/runtime/overlay_behaviour.hpp>

#include <algorithm>
#include <cstdint>
#include <format>
#include <utility>
#include <vector>

#include "accounts/account_settings.hpp"
#include "app/arisa/confirmation.hpp"
#include "app/arisa/couch_bridge.hpp"
#include "app/arisa/shell_model.hpp"
#include "app/arisa/window.hpp"
#include "app/app_settings.hpp"
#include "app/notifier.hpp"
#include "app/strings.hpp"
#include "consoles/console_actions.hpp"
#include "consoles/host.hpp"
#include "consoles/host_catalog.hpp"
#include "log/app_log.hpp"
#include "log/log.hpp"
#include "network/network_settings.hpp"
#include "network/wireguard_manager.hpp"
#include "platform/factory.hpp"
#include "play/connect_failure.hpp"
#include "play/input_manager.hpp"
#include "play/lazy_session.hpp"
#include "play/session.hpp"
#include "play/net_coop_relay.hpp"
#include "play/session_ending.hpp"
#include "play/stream_launcher.hpp"
#include "play/stream_recovery.hpp"
#include "play/stream_route.hpp"
#include "play/stream_state.hpp"
#include "play/pad_choice.hpp"
#include "play/ui/connecting_screen.hpp"
#include "play/ui/couch_prompt.hpp"
#include "play/ui/login_pin_card.hpp"
#include "play/ui/pad_picker.hpp"
#include "play/ui/seat_passcode.hpp"
#include "play/ui/stream_dock.hpp"
#include "play/stream_settings.hpp"
#include "settings/developer_settings.hpp"
#include "settings/settings_store.hpp"
#include "util/text_format.hpp"

namespace akira::app::arisa {

namespace composition = ::arisa::composition;
namespace provider = ::arisa::provider;
namespace runtime = ::arisa::runtime;

StreamDriver::StreamDriver(Services& services, StreamStage& stage, Window& window, ShellModel& model, Notifier& notifier,
    settings::ui::ControlOptions& controlOptions, settings::ui::PictureOptions& picture, settings::ui::SoundOptions& sound,
    play::ui::Mapping& mapping, Couch couch, std::function<void()> ended)
    : services(services)
    , stage(stage)
    , window(window)
    , model(model)
    , controlOptions(controlOptions)
    , picture(picture)
    , sound(sound)
    , mapping(mapping)
    , couch(couch)
    , notifier(notifier)
    , ended(std::move(ended))
    , hud(services, stage)
{
}

StreamDriver::~StreamDriver()
{
    focusWatch.reset();
    fileLogQuestion.reset();
    loginPin.reset();
    coopWaitOverlay.reset();
    guestTouchIds.clear();
    guestInput.set_idle();
    connectLogFollow.reset();
    confirmLeave.reset();
    hud.hide();
    if (video == Video::shown)
        services.session.get().claimTouches(nullptr);
    if (connection)
        connection->leave(sessionStarted && services.appSettings.sleepOnExit() && host);
    passcode.reset();
    prompt.reset();
    closePicker();
    dock.reset();
    dockInput.reset();
    padsOwned.reset();
    stage.close();
    if (couch.table)
        couch.table->detach();
    connection.reset();
}

auto StreamDriver::modal(composition::Element content) -> runtime::OverlayHandle
{
    return stage.overlays().show(composition::OverlayLayer::dialog, std::move(content),
        runtime::OverlayBehaviour{
            .input = composition::OverlayInput::modal,
            .alignment = composition::Alignment::center,
        });
}

auto StreamDriver::prepareController() -> bool
{
    if (controllerReady)
        return true;
    controllerReady = services.session.get().initController();
    return controllerReady;
}

void StreamDriver::watchFocus()
{
    focusWatch = window.watchFocus([weak = weak_from_this()](bool focused) {
        if (const auto self = weak.lock())
            self->focusChanged(focused);
    });
}

void StreamDriver::prepare(const consoles::Host& target, std::string activity)
{
    if (connection || picker || fileLogQuestion)
        return;
    preparing = target.getHostName();
    model.connecting(target.getHostName());
    model.stage(play::ui::ConnectingScreen::Progress{
        .console = target.getHostName(), .status = activity, .step = 1, .activity = std::move(activity) });
}

bool StreamDriver::prepared(const consoles::Host& target) const
{
    return preparing == target.getHostName();
}

void StreamDriver::start(consoles::Host& target)
{
    preparing.reset();
    if (connection || picker || fileLogQuestion)
        return;
    discoveryHold.emplace(services.discoveryGate);
    if (services.developer.fileLogging())
    {
        askAboutFileLogging(target);
        return;
    }
    begin(target);
}

void StreamDriver::askAboutFileLogging(consoles::Host& target)
{
    asking = &target;
    std::vector<Confirmation::Choice> choices;
    choices.push_back(Confirmation::Choice{ .label = services.strings.text("akira/connection/file_logging_keep_on"),
        .chosen = [weak = weak_from_this()] {
            if (const auto self = weak.lock())
                self->fileLoggingAnswered(false);
        },
        .key = "file-logging.keep" });
    choices.push_back(Confirmation::Choice{ .label = services.strings.text("akira/connection/file_logging_turn_off"),
        .chosen = [weak = weak_from_this()] {
            if (const auto self = weak.lock())
                self->fileLoggingAnswered(true);
        },
        .emphasis = Confirmation::Emphasis::Prominent,
        .key = "file-logging.turn-off" });
    fileLogQuestion.emplace(modal(Confirmation(services.strings.text("akira/connection/file_logging_title"),
        services.strings.text("akira/connection/file_logging_warning"), std::move(choices),
        [weak = weak_from_this()] {
            if (const auto self = weak.lock())
                self->fileLoggingAnswered(false);
        })
                                      .dimmed("file-logging")));
    log::info("[ARISA] file logging is on; asking before connecting to {}", target.getHostName());
}

void StreamDriver::fileLoggingAnswered(bool turnOff)
{
    fileLogQuestion.reset();
    consoles::Host* target = std::exchange(asking, nullptr);
    if (turnOff)
    {
        services.developer.setFileLogging(false);
        services.store.save();
        log::AppLog::close();
        log::info("[ARISA] file logging turned off before connecting");
    }
    if (target)
        begin(*target);
}

void StreamDriver::begin(consoles::Host& target)
{
    if (connection || picker)
        return;
    if (!couch.table || !couch.model)
    {
        open(target, libchiaking::play::ConsoleHandover::fresh);
        return;
    }
    if (!prepareController())
    {
        endAttempt();
        fail(services.strings.text("akira/stream/failed_init_controller"), false);
        return;
    }
    pending = &target;
    finishPadChoice();
}

void StreamDriver::showPicker(play::ui::Couch::Picked picked)
{
    couch.model->askPad(couch.table->pads(), Clock::now(), std::move(picked));
    couch.table->watch(stage.captureButtons());
    pickerInput.emplace(stage.passInput(play::ui::PadPicker::passedButtons, play::ui::PadPicker::passedInput));
    picker.emplace(modal(composition::Element(play::ui::PadPicker(*couch.model, services.strings))));
}

void StreamDriver::closePicker()
{
    picker.reset();
    pickerInput.reset();
    if (couch.table)
        couch.table->unwatch();
}

void StreamDriver::finishPadChoice()
{
    const std::vector<play::CouchTable::Pad> pads = couch.table->pads();
    if (!play::PadChoice::worthAsking(pads))
    {
        log::info("[COUCH] {} pad(s), nothing worth asking", pads.size());
        if (const std::optional<play::PadId> preferred = play::PadChoice::fallback(pads))
            couch.table->choosePrimary(*preferred);
        padChosen(play::ui::Couch::Pick::Default, std::nullopt);
        return;
    }
    log::info("[COUCH] asking between {} pads", pads.size());
    showPicker([weak = weak_from_this()](play::ui::Couch::Pick pick, std::optional<play::PadId> pad) {
        if (const auto self = weak.lock())
            self->padChosen(pick, pad);
    });
}

void StreamDriver::padChosen(play::ui::Couch::Pick pick, std::optional<play::PadId> pad)
{
    closePicker();
    consoles::Host* target = pending;
    pending = nullptr;
    if (pick == play::ui::Couch::Pick::Cancelled)
    {
        log::info("[COUCH] pad choice abandoned before the stream started");
        endAttempt();
        return;
    }
    if (pick == play::ui::Couch::Pick::Chosen && pad)
        couch.table->choosePrimary(*pad);
    if (target)
        open(*target, libchiaking::play::ConsoleHandover::fresh);
}

void StreamDriver::padArrived(play::PadId pad)
{
    if (!couch.table || !couch.model || !connection || video != Video::shown)
        return;
    if (!couch.table->slotFree())
    {
        log::info("[COUCH] pad {} arrived but no seat is free", static_cast<std::uint32_t>(pad));
        return;
    }
    if (prompt || dock || picker || passcode)
    {
        log::info("[COUCH] pad {} arrived while the UI is busy, not prompting", static_cast<std::uint32_t>(pad));
        return;
    }
    pauseForUi();
    couch.model->arrived([weak = weak_from_this()](play::ui::Couch::Arrival answer) {
        if (const auto self = weak.lock())
            self->arrivalAnswered(answer);
    });
    prompt.emplace(modal(composition::Element(play::ui::CouchPrompt(*couch.model, services.strings))));
    log::info("[COUCH] showing the controller arrival prompt");
}

void StreamDriver::arrivalAnswered(play::ui::Couch::Arrival answer)
{
    prompt.reset();
    if (!connection)
        return;
    switch (answer)
    {
        case play::ui::Couch::Arrival::AddPlayer:
            arrivalDock = true;
            openDock(play::StreamControls::Control::Players);
            couch.model->invite();
            return;
        case play::ui::Couch::Arrival::NotNow:
        {
            couch.table->resolveArrival();
            const std::vector<play::CouchTable::Pad> pads = couch.table->pads();
            const bool seated = std::ranges::any_of(pads, [](const play::CouchTable::Pad& shown) {
                return shown.seat.has_value() && shown.seat->is_added();
            });
            if (!seated && play::PadChoice::worthAsking(pads))
            {
                log::info("[COUCH] opening the primary pad picker after Not now");
                showPicker([weak = weak_from_this()](play::ui::Couch::Pick pick, std::optional<play::PadId> pad) {
                    const auto self = weak.lock();
                    if (!self)
                        return;
                    self->closePicker();
                    if (pick == play::ui::Couch::Pick::Chosen && pad)
                        self->couch.table->choosePrimary(*pad);
                    self->resumeAfterUi();
                });
                return;
            }
            resumeAfterUi();
            return;
        }
        case play::ui::Couch::Arrival::Dismissed:
            couch.table->resolveArrival();
            resumeAfterUi();
            return;
    }
}

void StreamDriver::passcodeClosed()
{
    passcode.reset();
    if (pausedForPasscode)
        resumeAfterUi();
    pausedForPasscode = false;
}

void StreamDriver::pauseForUi()
{
    if (!connection)
        return;
    connection->setInputSuppressed(true);
    services.session.get().setVideoPaused(true);
    padsOwned.reset();
}

void StreamDriver::resumeAfterUi()
{
    if (!connection)
        return;
    services.session.get().setVideoPaused(false);
    connection->setInputSuppressed(false);
    if (video == Video::shown && !dock)
        padsOwned.emplace(stage.blockInput());
}

auto StreamDriver::couchVisible() const -> bool
{
    return couch.model && (picker || prompt || passcode || dock);
}

void StreamDriver::open(consoles::Host& target, libchiaking::play::ConsoleHandover handover)
{
    if (connection)
        return;

    play::Session& session = services.session.get();
    const play::StreamRoute route(target.isRemote(), services.wireGuard.isConnected(), target.isPS5());
    services.streamState.setProfile(route.profile());
    session.setVolume(services.stream.volume());

    followConnectLog(target);
    log::info("[ARISA] starting stream to {}", target.getHostName());
    if (!prepareController())
    {
        endAttempt();
        fail(services.strings.text("akira/stream/failed_init_controller"), false);
        return;
    }

    play::StreamLauncher launcher(session, services.platform, services.preferences, services.accounts,
        services.dispatcher, services.core);
    auto opened = launcher.open(target, weak_from_this(), handover, route.context());
    if (!opened)
    {
        log::error("[ARISA] the stream could not start: failure {}", static_cast<int>(opened.error()));
        session.freeVideo();
        endAttempt();
        fail(services.strings.format("akira/connection/connect_failed_title", services.strings.text(failureKey(opened.error()))),
            false);
        return;
    }

    connection = std::move(*opened);
    backgroundPause.emplace();
    host = &target;
    lastConsole = target.getHostName();
    sessionStarted = false;
    loginPinEntered = false;
    controls = play::StreamControls();
    controls.offerSleep(true);
    session.setStatsOverlayMode(overlayMode(services.stream.diagnostics().level));
    controls.showStats(session.getStatsOverlayMode());
    hud.restart(services.stream.diagnostics());
    if (couch.table && couch.model)
    {
        controls.offerPlayers();
        controls.enablePlayers(true);
        couch.table->attach(connection, target.isPS5());
    }
    flow.restart();
    model.connecting(target.getHostName());
}

void StreamDriver::tick()
{
    const int wait_left = play::NetCoopRelay::instance().restartCountdownRemaining();
    if (wait_left > 0)
    {
        if (coopWaitShownSecs != wait_left)
        {
            coopWaitShownSecs = wait_left;
            coopWaitOverlay = modal(::arisa::components::VStack(
                ::arisa::components::VStackOptions{
                    .alignment = ::arisa::components::HorizontalAlignment::center,
                    .spacing = ::arisa::theme::Space{ 8.0F } },
                ::arisa::components::Text("Wait to restart stream")
                    .font(::arisa::theme::Font::headline)
                    .font_weight(::arisa::theme::Font::Weight::semibold),
                ::arisa::components::Text(std::to_string(wait_left))
                    .font(::arisa::theme::Font::system(28.0F, ::arisa::theme::Font::Weight::bold).monospaced_digit())
                    .foreground_style(::arisa::theme::ColourRole::accent))
                .padding(::arisa::theme::Insets::symmetric(::arisa::theme::Space{ 28.0F }, ::arisa::theme::Space{ 20.0F }))
                .glass_panel(::arisa::components::PanelRadius::large));
        }
    }
    else if (coopWaitOverlay)
    {
        coopWaitOverlay.reset();
        coopWaitShownSecs = 0;
    }

    if (couchVisible())
        couch.model->tick(Clock::now());
    if (!connection && play::NetCoopRelay::instance().role() == play::CoopRole::Guest)
    {
        auto& relay = play::NetCoopRelay::instance();
        if (relay.isHostDisconnected())
        {
            log::info("[ARISA] Net Co-Op host ended session or timed out");
            relay.stop();
            stop();
            notifier.notify("Host ended Net Co-Op");
            return;
        }
        const std::string ip = relay.targetIp();
        if (!sessionStarted)
        {
            if (lastConsole != "Net Co-Op (" + ip + ")")
            {
                lastConsole = "Net Co-Op (" + ip + ")";
                model.connecting(lastConsole);
                model.stage(play::ui::ConnectingScreen::Progress{
                    .console = lastConsole,
                    .status = "Waiting for Host to enable Net Co-Op...",
                    .step = 1,
                    .activity = "Waiting for Host (" + ip + ")...",
                });
            }
            if (!relay.hasCodecInfo())
            {
                static auto last_hello = Clock::now();
                const auto now = Clock::now();
                if (now - last_hello >= std::chrono::milliseconds(500))
                {
                    last_hello = now;
                    relay.requestKeyframe();
                }
                return;
            }
            services.session.get().setVolume(services.stream.volume());
            if (!prepareController() || !services.session.get().startGuestRelay(ip, relay.isHevc(), relay.hostWidth(), relay.hostHeight()))
            {
                relay.stop();
                stop();
                fail("Failed to start Net Co-Op guest session", false);
                return;
            }
            sessionStarted = true;
            model.connecting(lastConsole);
        }
        if (relay.consumeResolutionChange() && sessionStarted)
        {
            log::info("[ARISA] Net Co-Op host changed resolution to {}x{}", relay.hostWidth(), relay.hostHeight());
            services.session.get().freeVideo();
            services.session.get().startGuestRelay(ip, relay.isHevc(), relay.hostWidth(), relay.hostHeight());
        }
        followStage();
        if (video != Video::shown)
        {
            static auto last_req = Clock::now();
            const auto now = Clock::now();
            if (now - last_req >= std::chrono::milliseconds(1000))
            {
                last_req = now;
                relay.requestKeyframe();
            }
            return;
        }
        if (!dock && !prompt && !passcode && !picker)
            followMenu();
        hud.sample();
        if (const std::optional<play::DiagnosticsAppearance> chosen = hud.follow())
            showDiagnostics(*chosen);
        {
            if (!dock)
            {
                services.session.get().UpdateControllerState(guestInput);
            }
            else
            {
                services.session.get().forgetTouches();
                guestInput.set_idle();
            }
            play::NetCoopRelay::instance().sendGuestInput(guestInput.state());
        }
        if (!services.session.get().mainLoop())
        {
            play::NetCoopRelay::instance().stop();
            stop();
        }
        return;
    }
    if (!connection)
        return;

    followStage();
    if (!connection)
        return;

    if (video != Video::shown)
    {
        model.stage(connectingProgress());
        return;
    }

    if (!dock && !prompt && !passcode && !picker)
        followMenu();
    hud.sample();
    if (const std::optional<play::DiagnosticsAppearance> chosen = hud.follow())
        showDiagnostics(*chosen);

    if (!services.session.get().mainLoop())
    {
        log::warning("[ARISA] the session main loop stopped");
        connection->leave(false);
        stop();
    }
}

void StreamDriver::followStage()
{
    stage.follow();
    if (window.takeVideoStart() && video == Video::off)
        video = Video::starting;
    if (const std::optional<std::string> refused = stage.takeRefusal())
    {
        log::error("[ARISA] the stream could not take over the display: {}", *refused);
        connection->leave(false);
        stop();
        fail(services.strings.format("akira/stream/session_ended", *refused), false);
        return;
    }
    if (video == Video::starting && stage.embedded())
        enterVideo();
}

void StreamDriver::enterVideo()
{
    if (video == Video::shown)
        return;
    video = Video::shown;
    stopConnectLog();
    padsOwned.emplace(stage.blockInput());
    services.platform.display().streaming(true);
    model.streaming();
    hud.claimTouches();
    if (play::InputManager* input = services.session.get().getInputManager())
        input->setScreenshotChord(services.appSettings.screenshotChord());
    if (!dock)
        hud.show();
    log::info("[ARISA] video owns the screen; akira presents and the overlay is embedded");
    play::NetCoopRelay::coopLog("STAGE: enterVideo() reached!");
}

void StreamDriver::followMenu()
{
    play::InputManager* input = services.session.get().getInputManager();
    const bool held = input != nullptr && input->menuHeld();
    if (menuHold.update(held, play::MenuHold::Clock::now()))
        openDock();
}

void StreamDriver::openDock(std::optional<play::StreamControls::Control> opening)
{
    const bool is_guest = !connection && play::NetCoopRelay::instance().role() == play::CoopRole::Guest;
    if (!connection && !is_guest)
        return;
    play::Session& session = services.session.get();
    if (connection)
    {
        connection->setInputSuppressed(true);
        session.setVideoPaused(true);
    }
    session.muteHaptics(true);
    if (!padsOwned)
        padsOwned.emplace(stage.blockInput());
    dockInput.emplace(stage.passInput(play::ui::StreamDock::passedButtons, play::ui::StreamDock::passedInput));
    hud.hide();
    hud.keepPosition();
    if (couch.model && !is_guest)
        couch.model->refresh();
    const bool players = !is_guest && couch.model && host;
    std::vector<play::StreamControls::Control> shown_controls = controls.controls();
    if (is_guest)
        shown_controls = { play::StreamControls::Control::Pad, play::StreamControls::Control::Power };
    dock.emplace(stage.overlays().show(composition::OverlayLayer::dialog,
        play::ui::StreamDock(
            play::ui::StreamDock::Session{
                .console = host ? host->getHostName() : lastConsole,
                .controls = std::move(shown_controls),
                .sleepOffered = !is_guest && controls.offersSleep(),
                .homeOffered = !is_guest && host != nullptr,
                .diagnostics = services.stream.diagnostics(),
                .players = players,
                .opening = opening,
                .profile = services.streamState.profile(),
            },
            *this, controlOptions, &picture, &sound, mapping, couch.model, services.strings),
        runtime::OverlayBehaviour{
            .input = composition::OverlayInput::modal,
            .alignment = composition::Alignment::bottom,
        }));
    log::info("[ARISA] stream dock opened");
}

void StreamDriver::closeDock()
{
    mapping.cancel();
    if (couch.model)
        couch.model->close();
    if (arrivalDock && couch.table)
        couch.table->resolveArrival();
    arrivalDock = false;
    const bool wasOpen = dock.has_value();
    dock.reset();
    dockInput.reset();
    if (wasOpen)
        services.session.get().muteHaptics(false);
    if (wasOpen && video == Video::shown && connection)
        hud.show();
}

void StreamDriver::resume()
{
    const bool is_guest = !connection && play::NetCoopRelay::instance().role() == play::CoopRole::Guest;
    if (!connection && !is_guest)
        return;
    closeDock();
    if (connection)
    {
        services.session.get().setVideoPaused(false);
        connection->setInputSuppressed(false);
    }
    log::info("[ARISA] stream resumed");
}

auto StreamDriver::offersRest() const -> bool
{
    return sessionStarted && services.appSettings.sleepOnExit() && host && controls.offersSleep();
}

void StreamDriver::leave(bool rest)
{
    if (!connection && play::NetCoopRelay::instance().role() == play::CoopRole::Guest)
    {
        play::NetCoopRelay::instance().stop();
        stop();
        notifier.notify("Disconnected from Net Co-Op");
        return;
    }
    if (!connection || confirmLeave)
        return;
    if (!rest && offersRest())
    {
        askRest();
        return;
    }
    finishLeave(rest);
}

void StreamDriver::askRest()
{
    const std::string console = host ? host->getHostName() : lastConsole;
    std::vector<Confirmation::Choice> choices;
    choices.push_back(Confirmation::Choice{ .label = services.strings.text("akira/stream/keep_on"),
        .chosen = [weak = weak_from_this()] {
            if (const auto self = weak.lock())
                self->finishLeave(false);
        },
        .key = "leave-confirm.keep" });
    choices.push_back(Confirmation::Choice{ .label = services.strings.text("akira/stream/turn_off"),
        .chosen = [weak = weak_from_this()] {
            if (const auto self = weak.lock())
                self->finishLeave(true);
        },
        .emphasis = Confirmation::Emphasis::Prominent,
        .key = "leave-confirm.turn-off" });
    confirmLeave.emplace(modal(Confirmation(services.strings.format("akira/stream/turn_off_title", console),
        services.strings.text("akira/stream/turn_off_message"), std::move(choices),
        [weak = weak_from_this()] {
            if (const auto self = weak.lock())
                self->confirmLeave.reset();
        })
                                   .dimmed("leave-confirm")));
    log::info("[ARISA] asking whether {} should rest", console);
}

void StreamDriver::finishLeave(bool rest)
{
    confirmLeave.reset();
    if (!connection)
        return;
    log::info("[ARISA] leaving the stream, rest={}", rest);
    const std::string console = host ? host->getHostName() : lastConsole;
    connection->leave(rest);
    stop();
    notifier.notify(services.strings.format(rest ? "akira/stream/going_to_rest" : "akira/stream/disconnected_from", console));
}

void StreamDriver::cancel()
{
    if (!connection && play::NetCoopRelay::instance().role() == play::CoopRole::Guest)
    {
        log::info("[ARISA] Net Co-Op guest connection cancelled");
        play::NetCoopRelay::instance().stop();
        stop();
        notifier.notify(services.strings.text("akira/connection/cancelled"));
        return;
    }
    if (!connection && (preparing || discoveryHold))
    {
        log::info("[ARISA] connection cancelled before the stream started");
        endAttempt();
        notifier.notify(services.strings.text("akira/connection/cancelled"));
        return;
    }
    if (!connection)
        return;
    log::info("[ARISA] connection cancelled");
    connection->leave(false);
    stop();
    notifier.notify(services.strings.text("akira/connection/cancelled"));
}

void StreamDriver::reconnect()
{
    if (connection)
        return;
    consoles::Host* const target = services.hosts.find(lastConsole);
    if (!target)
    {
        typedPin.reset();
        return;
    }
    if (!discoveryHold)
        discoveryHold.emplace(services.discoveryGate);
    notifier.notify(services.strings.text("akira/stream/reconnecting"));
    open(*target, libchiaking::play::ConsoleHandover::just_left);
}

void StreamDriver::restart()
{
    if (!connection || !host)
        return;
    log::info("[ARISA] restarting the stream with new settings");
    connection->leave(false);
    stop();
    reconnect();
}

void StreamDriver::restartCoopResolution()
{
    if (!connection || !host)
        return;
    log::info("[ARISA] returning to main menu for 6s PS5 cooldown before Net Co-Op resolution change");
    auto& relay = play::NetCoopRelay::instance();
    relay.clearCachedParamSets();
    relay.startRestartCountdown(6);
    connection->leave(false);
    stop(true);
}

void StreamDriver::goHome()
{
    if (!connection)
        return;
    if (!services.session.get().goHome())
    {
        notifier.notify(services.strings.text("akira/stream_menu/go_home_refused"));
        return;
    }
    log::info("[ARISA] asked the console to go to its Home screen");
}

void StreamDriver::tuneColour(play::ColourAdjustments colour)
{
    services.session.get().setColour(colour);
}

void StreamDriver::tuneVolume(play::Volume volume)
{
    services.session.get().setVolume(volume);
}

void StreamDriver::resetMotion()
{
    if (play::InputManager* input = services.session.get().getInputManager())
        input->resetMotionControls();
}

void StreamDriver::showDiagnostics(play::DiagnosticsAppearance appearance)
{
    const play::StatsOverlayMode mode = overlayMode(appearance.level);
    services.session.get().setStatsOverlayMode(mode);
    controls.showStats(mode);
    hud.appear(appearance);
    if (services.stream.diagnostics() == appearance)
        return;
    services.stream.setDiagnostics(appearance);
    services.store.save();
}

auto StreamDriver::overlayMode(play::DiagnosticsAppearance::Level level) -> play::StatsOverlayMode
{
    switch (level)
    {
        case play::DiagnosticsAppearance::Level::Off: return play::StatsOverlayMode::Off;
        case play::DiagnosticsAppearance::Level::Compact: return play::StatsOverlayMode::Compact;
        case play::DiagnosticsAppearance::Level::Standard:
        case play::DiagnosticsAppearance::Level::Full: break;
    }
    return play::StatsOverlayMode::Full;
}

auto StreamDriver::diagnostics() -> play::DiagnosticsReport
{
    return hud.report();
}

void StreamDriver::focusChanged(bool focused)
{
    if (!focused || !connection)
        return;
    if (!play::StreamRecovery::watchesFocus(services.networkSettings.autoReconnect(), sessionStarted))
        return;
    const bool alive = play::StreamRecovery::sessionAlive(connection->state());
    if (!play::StreamRecovery::lost(video == Video::shown, alive))
        return;
    log::info("[ARISA] the stream died while the app was in the background");
    connection->leave(false);
    stop();
    model.ended(ShellModel::Ending{ .title = services.strings.text("akira/stream/disconnected_reconnect"),
        .reconnect = true });
}

void StreamDriver::stop(bool keepRelay)
{
    if (!keepRelay && play::NetCoopRelay::instance().role() != play::CoopRole::None)
        play::NetCoopRelay::instance().stop();
    confirmLeave.reset();
    loginPin.reset();
    stopConnectLog();
    closeDock();
    passcode.reset();
    prompt.reset();
    closePicker();
    pausedForPasscode = false;
    if (couch.model)
        couch.model->reset();
    if (couch.table)
        couch.table->detach();
    hud.hide();
    hud.keepPosition();
    if (video == Video::shown)
        services.session.get().claimTouches(nullptr);
    padsOwned.reset();
    stage.close();
    if (video == Video::shown)
        services.platform.display().streaming(false);
    video = Video::off;
    sessionStarted = false;
    services.streamState.setActive(false);
    connection.reset();
    backgroundPause.reset();
    services.session.get().freeVideo();
    host = nullptr;
    lastConsole.clear();
    menuHold = play::MenuHold();
    endAttempt();
    log::info("[ARISA] stream stopped; back on the console list");
}

void StreamDriver::endAttempt()
{
    closePicker();
    fileLogQuestion.reset();
    pending = nullptr;
    asking = nullptr;
    preparing.reset();
    typedPin.reset();
    stopConnectLog();
    if (controllerReady)
        services.session.get().freeController();
    controllerReady = false;
    discoveryHold.reset();
    model.home();
    if (ended)
        ended();
}

void StreamDriver::fail(const std::string& text, bool offerReconnect)
{
    const std::size_t split = text.find("\n\n");
    model.ended(ShellModel::Ending{
        .title = split == std::string::npos ? text : text.substr(0, split),
        .message = split == std::string::npos ? std::string() : text.substr(split + 2),
        .reconnect = offerReconnect,
    });
}

void StreamDriver::onConnectProgress(const libchiaking::play::ConnectProgress& progress)
{
    log::info("[ARISA] connect progress: step {} attempt {}", static_cast<int>(progress.step), progress.attempt);
    flow.follow(progress.step, progress.reconnecting);
}

auto StreamDriver::failureKey(play::StreamLauncher::Failure failure) -> const char*
{
    switch (failure)
    {
        case play::StreamLauncher::Failure::NotRegistered: return "akira/connection/fail_regist";
        case play::StreamLauncher::Failure::Worker: return "akira/connection/failed_create_thread";
        case play::StreamLauncher::Failure::NoPreferences:
        case play::StreamLauncher::Failure::Codec:
        case play::StreamLauncher::Failure::Video: break;
    }
    return "akira/connection/fail_generic";
}

void StreamDriver::onPlaying()
{
    flow.connected();
    sessionStarted = true;
    if (typedPin && host)
        consoles::ConsoleActions(services.hosts, services.store, services.accounts, services.developer, services.wireGuard,
            services.core)
            .setConsolePin(*host, *std::exchange(typedPin, std::nullopt));
    log::info("[ARISA] session playing");
    notifier.notify(services.strings.format("akira/stream/connected_to", host ? host->getHostName() : lastConsole));
}

void StreamDriver::onEnded(const libchiaking::play::Outcome& outcome)
{
    if (!connection)
        return;
    const play::SessionEnding ending(outcome, play::SessionEnding::Situation{
        .loginPinEntered = loginPinEntered,
        .duringConnect = video != Video::shown,
        .consoleAwake = host && host->isAwake(),
        .primaryPs4 = host && host->facts().primaryPs4,
    });
    const std::string reason = services.strings.text(ending.reasonKey());
    if (ending.verdict() == play::SessionEnding::Verdict::Reconnect)
    {
        log::info("[ARISA] the first login PIN was entered; reconnecting once");
        loginPinEntered = false;
        std::optional<libchiaking::AccessCode> typed = std::exchange(typedPin, std::nullopt);
        stop();
        typedPin = std::move(typed);
        reconnect();
        return;
    }
    stop();
    switch (ending.verdict())
    {
        case play::SessionEnding::Verdict::Stopped:
            notifier.notify(services.strings.text("akira/stream/quit_stopped"));
            return;
        case play::SessionEnding::Verdict::Unpaired:
            fail(services.strings.text("akira/stream/ps4_console_unregistered"), false);
            return;
        case play::SessionEnding::Verdict::Reconnect:
        case play::SessionEnding::Verdict::Failed:
            break;
    }
    fail(ending.duringConnect()
            ? services.strings.format("akira/connection/connect_failed_title",
                  services.strings.text(ending.connectFailureKey()))
            : services.strings.format("akira/stream/session_ended", reason),
        false);
}

void StreamDriver::onRefused(const libchiaking::play::StartRefusal& refusal)
{
    if (!connection)
        return;
    const char* key = play::ConnectFailure::forRefusal(refusal.kind());
    if (host && host->facts().primaryPs4)
        key = play::ConnectFailure::forPrimaryPs4(key);
    stop();
    fail(services.strings.format("akira/connection/connect_failed_title", services.strings.text(key)), false);
}

void StreamDriver::onLoginPinNeeded(bool previousWasWrong)
{
    if (!connection)
        return;
    if (previousWasWrong)
        typedPin.reset();
    std::optional<libchiaking::AccessCode> saved =
        typedPin ? std::optional(typedPin->clone()) : host ? host->consolePin() : std::nullopt;
    switch (play::StreamRecovery::loginPin(previousWasWrong, saved.has_value(), true))
    {
        case play::StreamRecovery::LoginPinStep::SubmitSaved:
            if (connection->submitLoginPin(std::move(*saved)))
            {
                notifier.notify(services.strings.text("akira/stream/auto_login_pin"));
                return;
            }
            log::warning("[ARISA] the saved login PIN could not be sent; asking instead");
            break;
        case play::StreamRecovery::LoginPinStep::Ask:
            break;
    }
    askLoginPin(previousWasWrong);
}

void StreamDriver::askLoginPin(bool retry)
{
    loginPin.reset();
    loginPin.emplace(modal(composition::Element(play::ui::LoginPinCard(retry, *this, services.strings))));
    log::info("[ARISA] asking for the login PIN, retry={}", retry);
}

void StreamDriver::submitLoginPin(libchiaking::AccessCode pin)
{
    loginPin.reset();
    if (!connection)
        return;
    if (!connection->submitLoginPin(pin.clone()))
        log::warning("[ARISA] the login PIN could not be sent");
    loginPinEntered = true;
    typedPin = std::move(pin);
}

void StreamDriver::cancelLoginPin()
{
    loginPin.reset();
    log::info("[ARISA] login PIN cancelled");
    cancel();
}

void StreamDriver::followConnectLog(const consoles::Host& target)
{
    stopConnectLog();
    if (services.appSettings.connectionShowStages())
        return;
    connectLog.emplace(connectLogLines, log::LogTail::Stamp::Clock);
    if (services.appSettings.hideAccountName())
    {
        for (const accounts::Profile& profile : services.accounts.profiles())
        {
            connectLog->mask(profile.onlineId, services.appSettings.maskAccountName(profile.onlineId));
            connectLog->mask(profile.accountText(), services.appSettings.maskAccountName(profile.accountText()));
        }
    }
    connectLogFollow.emplace(log::Log::process().subscribe([tail = &*connectLog](const log::Entry& entry) {
        tail->push(entry.message);
    }));
    connectLog->push(services.strings.text("akira/connection/starting"));
}

void StreamDriver::stopConnectLog()
{
    connectLogFollow.reset();
    connectLog.reset();
}

auto StreamDriver::connectingProgress() const -> play::ui::ConnectingScreen::Progress
{
    play::ui::ConnectingScreen::Progress shown =
        play::ui::ConnectingScreen::progressOf(flow.ring(), host ? host->getHostName() : lastConsole, services.strings);
    if (connectLog)
    {
        shown.stages = false;
        shown.log = connectLog->lines();
    }
    return shown;
}

void StreamDriver::onSeatPasscodeNeeded(libchiaking::controllers::SeatNumber seat, bool retry)
{
    log::info("[COUCH] passcode request for player {} (retry: {})", seat.index() + 1, retry);
    if (!connection)
        return;
    if (!couch.model)
    {
        connection->removePlayer(seat);
        return;
    }
    if (passcode)
    {
        log::info("[COUCH] passcode prompt already open, ignoring the repeat");
        return;
    }
    pausedForPasscode = !dock && !prompt;
    if (pausedForPasscode)
        pauseForUi();
    couch.model->askPasscode(seat, retry, [weak = weak_from_this()] {
        if (const auto self = weak.lock())
            self->passcodeClosed();
    });
    passcode.emplace(modal(composition::Element(play::ui::SeatPasscode(*couch.model, services.strings))));
}

void StreamDriver::onSeatRefused(libchiaking::controllers::SeatNumber seat, const libchiaking::play::SeatRefusal& refusal)
{
    const std::uint8_t status = play::ConnectFailure::seatStatus(refusal);
    log::error("[COUCH] player {} could not join, status {}", seat.index() + 1, status);
    notifier.notify(status == 1 ? services.strings.format("akira/couch/join_failed_not_signed_in", seat.index() + 1)
                                : services.strings.format("akira/couch/join_failed_status", seat.index() + 1, static_cast<int>(status)));
}

void StreamDriver::onSeatDropped(libchiaking::controllers::SeatNumber seat)
{
    log::info("[COUCH] the console dropped player {}", seat.index() + 1);
    notifier.notify(services.strings.format("akira/couch/join_failed_status", seat.index() + 1,
        static_cast<int>(libchiaking::play::SeatRefusal::passcode_attempts_status)));
}

}
