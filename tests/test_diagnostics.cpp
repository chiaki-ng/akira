#include "test_util.hpp"

#include <chrono>
#include <filesystem>
#include <format>

#include "play/diagnostics_history.hpp"
#include "play/diagnostics_report.hpp"
#include "play/stream_settings.hpp"
#include "settings/settings_store.hpp"

using akira::play::DiagnosticsAppearance;
using akira::play::DiagnosticsHistory;
using akira::play::DiagnosticsReport;
using akira::play::StreamStats;

namespace {

auto scratchFolder() -> std::filesystem::path
{
    return std::filesystem::temp_directory_path()
        / std::format("akira-diagnostics-{}", std::chrono::steady_clock::now().time_since_epoch().count());
}

auto steady() -> StreamStats
{
    StreamStats stats;
    stats.requested_fps = 60;
    stats.requested_height = 1080;
    stats.source_fps = 60.0f;
    stats.measured_bitrate_mbps = 20.0f;
    stats.visual_ms = 6.0f;
    stats.decode_ms = 4.6f;
    stats.draw_ms = 1.2f;
    stats.rtt_valid = true;
    stats.rtt_ms = 12.0f;
    return stats;
}

}

TEST(diagnostics_history_counts_frames_lost_per_interval)
{
    DiagnosticsHistory history;
    StreamStats stats = steady();
    stats.network_frames_lost = 100;
    history.record(stats, 0.5);
    stats.network_frames_lost = 103;
    history.record(stats, 0.5);
    CHECK_EQ(history.recent(&DiagnosticsHistory::Interval::framesLost), std::uint64_t{ 3 });
    const std::vector<std::size_t> marks = history.marks(DiagnosticsHistory::Event::NetworkLoss);
    REQUIRE(marks.size() == 1);
    CHECK_EQ(marks.front(), DiagnosticsHistory::capacity - 1);
}

TEST(diagnostics_history_keeps_its_capacity_and_window)
{
    DiagnosticsHistory history;
    StreamStats stats = steady();
    for (std::size_t step = 0; step < DiagnosticsHistory::capacity + 30; ++step)
    {
        stats.network_frames_lost += 1;
        history.record(stats, 0.5);
    }
    CHECK_EQ(history.series(&DiagnosticsHistory::Frame::bitrateMbps).size(), DiagnosticsHistory::capacity);
    CHECK_EQ(history.recent(&DiagnosticsHistory::Interval::framesLost), std::uint64_t{ DiagnosticsHistory::window });
}

TEST(diagnostics_report_grades_assembly_by_recent_losses)
{
    DiagnosticsHistory history;
    StreamStats stats = steady();
    history.record(stats, 0.5);
    stats.network_frames_lost = 12;
    history.record(stats, 0.5);
    const DiagnosticsReport report(DiagnosticsReport::Sample{ .stats = stats }, history);
    const std::vector<DiagnosticsReport::Stage> stages = report.stages();
    REQUIRE(stages.size() == 5);
    CHECK(stages[1].kind == DiagnosticsReport::StageKind::Assembly);
    CHECK_EQ(stages[1].headline, std::string("12"));
    CHECK(stages[1].tone == DiagnosticsReport::Tone::Bad);
    CHECK(report.overallTone() == DiagnosticsReport::Tone::Bad);
    const std::optional<DiagnosticsReport::Alert> alert = report.compactAlert();
    REQUIRE(alert.has_value());
    CHECK(alert->kind == DiagnosticsReport::StageKind::Assembly);
}

TEST(diagnostics_report_is_quiet_on_a_healthy_stream)
{
    DiagnosticsHistory history;
    history.record(steady(), 0.5);
    const DiagnosticsReport report(DiagnosticsReport::Sample{ .stats = steady() }, history);
    CHECK(report.compactTone() == DiagnosticsReport::Tone::Good);
    CHECK(!report.compactAlert().has_value());
    CHECK_EQ(report.rttValue(), std::string("12 ms"));
    CHECK_EQ(report.fullSections().size(), std::size_t{ 4 });
}

TEST(diagnostics_appearance_persists_in_the_overlay_table)
{
    const std::filesystem::path root = scratchFolder();
    {
        akira::settings::SettingsStore store(root);
        akira::play::StreamSettings stream(store, false);
        store.finishLoading();
        stream.setDiagnostics(DiagnosticsAppearance{ .level = DiagnosticsAppearance::Level::Standard,
            .glass = DiagnosticsAppearance::Glass::ClearDimmed,
            .layout = DiagnosticsAppearance::Layout::Floating });
        store.save();
    }
    {
        akira::settings::SettingsStore store(root);
        akira::play::StreamSettings stream(store, false);
        store.finishLoading();
        const DiagnosticsAppearance expected{ .level = DiagnosticsAppearance::Level::Standard,
            .glass = DiagnosticsAppearance::Glass::ClearDimmed,
            .layout = DiagnosticsAppearance::Layout::Floating };
        CHECK(stream.diagnostics() == expected);
    }
    std::filesystem::remove_all(root);
}

TEST(diagnostics_display_reads_the_screen_and_not_the_stream_setting)
{
    StreamStats stats = steady();
    stats.screen_hz = 120;
    stats.generated_fps = 59.5f;
    const DiagnosticsHistory history;
    const auto displayOf = [&history](const StreamStats& shown) {
        return DiagnosticsReport({ .stats = shown }, history).stages().back();
    };
    CHECK_EQ(displayOf(stats).headline, std::string("120"));
    CHECK_EQ(displayOf(stats).rows[1].value, std::string("59.5 fps"));
    stats.generated_fps = 0.0f;
    CHECK(displayOf(stats).rows[1].keyed);
    stats.queue_ms = 40.0f;
    CHECK_EQ(displayOf(stats).rows[2].value, std::string("40 ms"));
}

TEST(diagnostics_render_adds_up_the_gpu_work_and_lists_decoding_apart)
{
    StreamStats stats = steady();
    const DiagnosticsHistory history;
    const auto renderOf = [&history](const StreamStats& shown) { return DiagnosticsReport({ .stats = shown }, history).stages()[3]; };
    CHECK_EQ(renderOf(stats).headline, std::string("1.2 / 16.7"));
    CHECK_EQ(renderOf(stats).rows[0].value, std::string("4.6 ms CPU"));
    CHECK(renderOf(stats).rows[1].keyed);
    CHECK(renderOf(stats).tone == DiagnosticsReport::Tone::Good);
    stats.draw_ms = 8.0f;
    stats.generation_ms = 5.3f;
    CHECK_EQ(renderOf(stats).headline, std::string("13.3 / 16.7"));
    CHECK_EQ(renderOf(stats).rows[1].value, std::string("5.3 ms"));
    CHECK(renderOf(stats).tone == DiagnosticsReport::Tone::Good);
    stats.draw_ms = 12.5f;
    CHECK(renderOf(stats).tone == DiagnosticsReport::Tone::Warning);
    stats.draw_ms = 16.0f;
    CHECK(renderOf(stats).tone == DiagnosticsReport::Tone::Bad);
    stats.draw_ms = 13.3f;
    stats.generation_ms = 0.0f;
    CHECK(renderOf(stats).tone == DiagnosticsReport::Tone::Warning);
    stats.draw_ms = 8.0f;
    stats.generation_ms = 5.3f;
    stats.decode_ms = 20.0f;
    CHECK(renderOf(stats).tone == DiagnosticsReport::Tone::Bad);
    CHECK_EQ(renderOf(stats).headline, std::string("13.3 / 16.7"));
}

TEST(diagnostics_latency_rows_add_up_to_the_total)
{
    StreamStats stats = steady();
    stats.latency_valid = true;
    stats.net_ms = 1.7f;
    stats.decode_ms = 9.5f;
    stats.present_ms = 0.0f;
    stats.queue_ms = 61.0f;
    stats.total_ms = 72.2f;
    const DiagnosticsHistory history;
    const DiagnosticsReport::Section latency = DiagnosticsReport({ .stats = stats }, history).fullSections().back();
    REQUIRE(latency.rows.size() == 4);
    CHECK_EQ(latency.rows[0].value, std::string("72 ms"));
    CHECK_EQ(latency.rows[1].value, std::string("1.7 ms"));
    CHECK_EQ(latency.rows[2].value, std::string("9.5 ms"));
    CHECK_EQ(latency.rows[3].value, std::string("61 ms"));
}
