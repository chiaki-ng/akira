#pragma once

#include <atomic>
#include <chrono>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include <libchiaking/kakusan.hpp>
#include <libchiaking/platform/platform.hpp>
#include <libchiaking/play.hpp>

#include "app/ui_dispatcher.hpp"
#include "play/share/door_caller.hpp"
#include "play/share/environment.hpp"
#include "play/share/guest_flow.hpp"
#include "play/share/guest_stage.hpp"
#include "play/share/host_stream.hpp"
#include "play/share/invitation.hpp"
#include "play/share/note.hpp"
#include "play/stream_link.hpp"

namespace akira::play::share {

class ShareGuestListener {
public:
    virtual ~ShareGuestListener() = default;

    virtual void onHostSilent(const std::string& ownAddress) = 0;
    virtual void onHostReached() = 0;
    virtual void onSeatAwaited() = 0;
    virtual void onHostStream(const HostStream& stream) = 0;
    virtual void onHostGone(GuestFlow::Ending ending) = 0;
};

class ShareGuest final : public StreamLink,
                        private libchiaking::kakusan::GuestVisitObserver,
                        private libchiaking::media::MediaSink {
public:
    ShareGuest(Environment environment, libchiaking::kakusan::Kakusan kakusan, GuestStage& stage,
        std::weak_ptr<ShareGuestListener> listener, app::UiDispatcher& dispatcher);
    ~ShareGuest() override;

    ShareGuest(const ShareGuest&) = delete;
    ShareGuest& operator=(const ShareGuest&) = delete;

    [[nodiscard]] auto open(Invitation invitation) -> bool;
    void play() { stageReady.store(true, std::memory_order_release); }

    void leave(bool restConsole) override;
    void setInputSuppressed(bool suppressed) override { inputSuppressed.store(suppressed, std::memory_order_release); }
    auto streaming() const -> bool override { return running.load(std::memory_order_acquire); }

private:
    using GuestVisit = libchiaking::kakusan::GuestVisit;
    using Phase = GuestFlow::Phase;

    static constexpr std::chrono::milliseconds doorWait{ 20 };
    static constexpr std::chrono::seconds revealAfter{ 2 };
    static constexpr std::uint8_t firstPs5Protocol = 12;

    void run(const libchiaking::platform::StopToken& stop);
    void visitDoor(const libchiaking::platform::StopToken& stop);
    [[nodiscard]] auto startPads(libchiaking::platform::Thread& pads) -> bool;
    void sendPad(const libchiaking::platform::StopToken& stop);
    void introduce();
    void act(const Note& note);
    [[nodiscard]] auto visit(std::string_view invitation) -> std::expected<void, GuestFlow::Ending>;
    void settle(const libchiaking::kakusan::VisitOutcome& outcome);
    auto endingOf(const libchiaking::kakusan::VisitOutcome& outcome) const -> GuestFlow::Ending;
    static auto endingOf(libchiaking::kakusan::Refusal refusal) -> GuestFlow::Ending;
    static auto endingOf(libchiaking::kakusan::EndReason reason) -> GuestFlow::Ending;
    auto phase() const -> Phase;
    void post(std::function<void(ShareGuestListener&)> work);

    void on_event(GuestVisit::Event event) override;
    void on_stream_description(const libchiaking::media::StreamDescription& description) override;
    auto on_video(const libchiaking::media::VideoUnit& unit) -> libchiaking::media::VideoResult override;
    void on_video_gap() override {}
    auto on_audio(const libchiaking::media::AudioUnit& unit) -> libchiaking::media::AudioResult override;
    void on_feedback(const libchiaking::controllers::ControllerFeedback& feedback) override;

    Environment environment;
    libchiaking::kakusan::Kakusan kakusan;
    GuestStage& stage;
    std::weak_ptr<ShareGuestListener> listener;
    app::UiDispatcher& dispatcher;
    std::shared_ptr<const bool> living = std::make_shared<const bool>(true);
    std::atomic<bool> stageReady{ false };
    std::atomic<bool> inputSuppressed{ false };
    std::atomic<bool> running{ false };

    mutable std::mutex mutex;
    GuestFlow flow;
    Note mine;
    bool verifying = false;
    bool verified = false;
    std::optional<libchiaking::kakusan::EndReason> ended;

    HostStream stream;
    bool announced = false;
    std::string shownAddress;
    std::optional<GuestFlow::Time> opened;
    bool reached = false;
    std::optional<libchiaking::media::AudioUnit> earlyFormat;
    std::unique_ptr<DoorCaller> door;
    std::unique_ptr<GuestVisit> visiting;
    libchiaking::platform::Thread visitThread;
    libchiaking::platform::Thread thread;
};

}
