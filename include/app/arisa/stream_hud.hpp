#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

#include <arisa/runtime/overlay_handle.hpp>

#include "app/arisa/stream_stage.hpp"
#include "app/services.hpp"
#include "play/diagnostics_history.hpp"
#include "play/diagnostics_report.hpp"
#include "play/stats_hud_placement.hpp"
#include "play/touch_claim.hpp"
#include "play/ui/stats_board.hpp"

namespace akira::app::arisa {

class StreamHud {
public:
    StreamHud(Services& services, StreamStage& stage);

    void restart(play::DiagnosticsAppearance appearance);
    void appear(play::DiagnosticsAppearance appearance);
    void claimTouches();
    void show();
    void hide();
    void keepPosition();
    void sample();
    auto follow() -> std::optional<play::DiagnosticsAppearance>;
    auto report() -> play::DiagnosticsReport;

private:
    using Clock = std::chrono::steady_clock;

    static constexpr std::chrono::milliseconds statsInterval{ 250 };
    static constexpr std::chrono::milliseconds historyInterval{ 500 };

    static auto tapped(play::DiagnosticsAppearance appearance, play::StatsHudPlacement::Tap tap)
        -> play::DiagnosticsAppearance;
    auto savedPosition() const -> std::optional<play::TouchClaim::Fraction>;
    void adoptPosition();
    auto decoder() -> std::string;

    Services& services;
    StreamStage& stage;
    play::StatsHudPlacement placement;
    play::ui::StatsBoard board;
    Clock::time_point nextStatsSample{};
    std::optional<Clock::time_point> lastHistorySample;
    play::DiagnosticsHistory history;
    std::uint64_t revision = 0;
    bool positionUnsaved = false;
    std::optional<::arisa::runtime::OverlayHandle> overlay;
};

}
