#include "app/arisa/stream_hud.hpp"

#include <algorithm>
#include <iterator>
#include <string>

#include "log/log.hpp"
#include "play/lazy_session.hpp"
#include "play/session.hpp"
#include "play/stream_settings.hpp"
#include "play/ui/diagnostics_overlay.hpp"
#include "settings/settings_store.hpp"

namespace akira::app::arisa {

namespace composition = ::arisa::composition;
namespace runtime = ::arisa::runtime;

StreamHud::StreamHud(Services& services, StreamStage& stage)
    : services(services)
    , stage(stage)
{
}

void StreamHud::restart(play::DiagnosticsAppearance appearance)
{
    board.show(appearance);
    history.reset();
    lastHistorySample.reset();
}

void StreamHud::appear(play::DiagnosticsAppearance appearance)
{
    board.show(appearance);
}

void StreamHud::claimTouches()
{
    placement.restore(savedPosition());
    services.session.get().claimTouches(&placement);
}

void StreamHud::show()
{
    const play::DiagnosticsAppearance appearance = services.stream.diagnostics();
    board.show(appearance);
    if (appearance.level == play::DiagnosticsAppearance::Level::Off || overlay)
        return;
    board.refresh(report());
    board.place(placement.origin(), placement.scale());
    nextStatsSample = Clock::now() + statsInterval;
    overlay.emplace(stage.overlays().show(composition::OverlayLayer::hud,
        play::ui::DiagnosticsOverlay(board, placement, services.strings),
        runtime::OverlayBehaviour{
            .input = composition::OverlayInput::passthrough,
            .alignment = composition::Alignment::top_leading,
            .transition = ::arisa::motion::Transition::opacity(),
        }));
    placement.show(true);
    log::info("[ARISA] stats HUD shown");
}

void StreamHud::hide()
{
    if (!overlay)
        return;
    overlay.reset();
    placement.show(false);
}

void StreamHud::keepPosition()
{
    adoptPosition();
    if (!positionUnsaved)
        return;
    positionUnsaved = false;
    services.store.save();
    log::info("[ARISA] stats HUD position saved");
}

void StreamHud::sample()
{
    const Clock::time_point now = Clock::now();
    if (lastHistorySample && now - *lastHistorySample < historyInterval)
        return;
    const double seconds = lastHistorySample
        ? std::chrono::duration<double>(now - *lastHistorySample).count()
        : std::chrono::duration<double>(historyInterval).count();
    lastHistorySample = now;
    history.record(services.session.get().getStreamStats(), seconds);
}

auto StreamHud::follow() -> std::optional<play::DiagnosticsAppearance>
{
    if (!overlay)
        return std::nullopt;
    const Clock::time_point now = Clock::now();
    if (now >= nextStatsSample)
    {
        board.refresh(report());
        nextStatsSample = now + statsInterval;
    }
    if (const std::uint64_t moved = placement.revision(); moved != revision)
    {
        revision = moved;
        board.place(placement.origin(), placement.scale());
    }
    std::optional<play::DiagnosticsAppearance> chosen;
    if (const std::optional<play::StatsHudPlacement::Tap> tap = placement.takeTapped())
        chosen = tapped(services.stream.diagnostics(), *tap);
    adoptPosition();
    return chosen;
}

auto StreamHud::report() -> play::DiagnosticsReport
{
    play::Session& session = services.session.get();
    return play::DiagnosticsReport(play::DiagnosticsReport::Sample{
                                       .stats = session.getStreamStats(),
                                       .upscaling = session.upscaling(),
                                       .decoder = decoder(),
                                       .context = session.connectionContext(),
                                   },
        history);
}

auto StreamHud::tapped(play::DiagnosticsAppearance appearance, play::StatsHudPlacement::Tap tap)
    -> play::DiagnosticsAppearance
{
    using Level = play::DiagnosticsAppearance::Level;
    using Layout = play::DiagnosticsAppearance::Layout;
    switch (tap)
    {
        case play::StatsHudPlacement::Tap::Compact: appearance.level = Level::Compact; break;
        case play::StatsHudPlacement::Tap::Standard: appearance.level = Level::Standard; break;
        case play::StatsHudPlacement::Tap::Full: appearance.level = Level::Full; break;
        case play::StatsHudPlacement::Tap::Layout:
            if (appearance.level != Level::Compact)
                appearance.layout = appearance.layout == Layout::Sheet ? Layout::Floating : Layout::Sheet;
            break;
        case play::StatsHudPlacement::Tap::Glass:
        {
            const auto& glasses = play::DiagnosticsAppearance::glasses;
            const auto at = std::ranges::find(glasses, appearance.glass);
            appearance.glass = at == glasses.end() || std::next(at) == glasses.end() ? glasses.front() : *std::next(at);
            break;
        }
    }
    return appearance;
}

auto StreamHud::savedPosition() const -> std::optional<play::TouchClaim::Fraction>
{
    const float x = services.stream.statsOverlayX();
    const float y = services.stream.statsOverlayY();
    if (x < 0.0f || y < 0.0f)
        return std::nullopt;
    return play::TouchClaim::Fraction{ .x = x, .y = y };
}

void StreamHud::adoptPosition()
{
    if (const std::optional<play::TouchClaim::Fraction> settled = placement.takeSettled())
    {
        services.stream.setStatsOverlayPosition(settled->x, settled->y);
        positionUnsaved = true;
    }
}

auto StreamHud::decoder() -> std::string
{
    play::Session& session = services.session.get();
    if (!session.getStreamStats().is_hardware_decoder)
        return "SW";
    return std::string(session.video().decoderStat());
}

}
