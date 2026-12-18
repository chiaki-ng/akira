#include "test_util.hpp"

#include <arisa/components/text.hpp>
#include <arisa/provider/headless/headless_factory.hpp>
#include <arisa/provider/standard/directory_assets.hpp>
#include <arisa/runtime/application.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <chrono>
#include <stop_token>
#include <thread>

#include "app/arisa/dispatcher.hpp"
#include "app/arisa/pad_capture.hpp"
#include "app/arisa/string_catalog.hpp"
#include "play/switch_button.hpp"

namespace {

using akira::app::arisa::Dispatcher;
using akira::app::arisa::StringCatalog;

auto headlessDispatcher(arisa::runtime::Application& application) -> Dispatcher
{
    return Dispatcher(application.root().dispatcher(), application.root().scheduler(),
        application.executors().background.get());
}

}

TEST(arisa_dispatcher_runs_a_post_on_the_next_frame)
{
    arisa::provider::headless::HeadlessProviderFactory providers;
    auto application = arisa::runtime::Application::create(providers, arisa::components::Text("akira"));
    REQUIRE(application.has_value());
    Dispatcher dispatcher = headlessDispatcher(*application);
    int ran = 0;
    dispatcher.post([&ran] { ++ran; });
    CHECK(ran == 0);
    REQUIRE(application->frame().has_value());
    CHECK(ran == 1);
}

TEST(arisa_dispatcher_runs_worker_jobs_off_the_root)
{
    using namespace std::chrono_literals;
    arisa::provider::headless::HeadlessProviderFactory providers;
    auto application = arisa::runtime::Application::create(providers, arisa::components::Text("akira"));
    REQUIRE(application.has_value());
    Dispatcher dispatcher = headlessDispatcher(*application);
    std::atomic<bool> done{false};
    dispatcher.runOnWorker([&done] { done.store(true); });
    for (int attempt = 0; attempt < 400 && !done.load(); ++attempt)
    {
        static_cast<void>(application->frame());
        std::this_thread::sleep_for(5ms);
    }
    CHECK(done.load());
}

TEST(arisa_dispatcher_waits_for_a_running_worker_job_before_it_goes)
{
    using namespace std::chrono_literals;
    arisa::provider::headless::HeadlessProviderFactory providers;
    auto application = arisa::runtime::Application::create(providers, arisa::components::Text("akira"));
    REQUIRE(application.has_value());
    std::atomic<bool> started{false};
    std::atomic<bool> finished{false};
    {
        Dispatcher dispatcher = headlessDispatcher(*application);
        dispatcher.runOnWorker([&started, &finished] {
            started.store(true);
            std::this_thread::sleep_for(100ms);
            finished.store(true);
        });
        for (int attempt = 0; attempt < 400 && !started.load(); ++attempt)
        {
            static_cast<void>(application->frame());
            std::this_thread::sleep_for(5ms);
        }
        REQUIRE(started.load());
    }
    CHECK(finished.load());
}

TEST(arisa_dispatcher_stops_a_worker_job_that_watches_its_token)
{
    using namespace std::chrono_literals;
    arisa::provider::headless::HeadlessProviderFactory providers;
    auto application = arisa::runtime::Application::create(providers, arisa::components::Text("akira"));
    REQUIRE(application.has_value());
    std::atomic<bool> started{false};
    std::atomic<bool> stopped{false};
    {
        Dispatcher dispatcher = headlessDispatcher(*application);
        dispatcher.runOnWorker([&started, &stopped](std::stop_token stop) {
            started.store(true);
            while (!stop.stop_requested())
                std::this_thread::sleep_for(1ms);
            stopped.store(true);
        });
        for (int attempt = 0; attempt < 400 && !started.load(); ++attempt)
        {
            static_cast<void>(application->frame());
            std::this_thread::sleep_for(5ms);
        }
        REQUIRE(started.load());
        dispatcher.drain();
        CHECK(stopped.load());
        bool ranAfterDrain = false;
        dispatcher.runOnWorker([&ranAfterDrain] { ranAfterDrain = true; });
        std::this_thread::sleep_for(20ms);
        CHECK(!ranAfterDrain);
    }
    CHECK(stopped.load());
}

TEST(arisa_strings_read_akira_catalog_and_fall_back_to_the_key)
{
    const arisa::provider::standard::DirectoryAssets assets(AKIRA_RESOURCES_DIR);
    const StringCatalog strings(assets, "en");
    CHECK(strings.loaded());
    CHECK(strings.text("akira/common/cancel") == "Cancel");
    CHECK(strings.text("akira/does/not/exist") == "akira/does/not/exist");
}

TEST(arisa_strings_pick_the_plural_form_for_the_count)
{
    const arisa::provider::standard::DirectoryAssets assets(AKIRA_RESOURCES_DIR);
    const StringCatalog english(assets, "en");
    CHECK(english.counted("akira/hosts/recent_weeks", 1) == "1 week ago");
    CHECK(english.counted("akira/hosts/recent_weeks", 2) == "2 weeks ago");
    CHECK(english.counted("akira/connection/step_of", 3, 6) == "Step 3 of 6");
    const StringCatalog chinese(assets, "zh-Hans");
    CHECK(chinese.counted("akira/hosts/recent_weeks", 1) == "1 周前");
}

TEST(arisa_pad_capture_offers_side_buttons_and_stick_directions)
{
    using akira::play::SwitchButton;
    using akira::play::bits;
    arisa::provider::PadState pad{ .connected = true,
        .buttons = arisa::provider::Buttons{ arisa::provider::Button::left_sl, arisa::provider::Button::a },
        .left = arisa::provider::Stick{ .x = -0.9F, .y = 0.1F },
        .right = arisa::provider::Stick{ .x = 0.0F, .y = 0.8F } };
    const std::uint64_t held = akira::app::arisa::PadCapture::bitsOf(pad);
    CHECK(held == (bits(SwitchButton::LeftSL) | bits(SwitchButton::A) | bits(SwitchButton::StickLLeft) | bits(SwitchButton::StickRUp)));
    pad.left = arisa::provider::Stick{ .x = 0.3F, .y = -0.7F };
    pad.right = {};
    pad.buttons = arisa::provider::Buttons{ arisa::provider::Button::left_sr };
    CHECK(akira::app::arisa::PadCapture::bitsOf(pad) == (bits(SwitchButton::LeftSR) | bits(SwitchButton::StickLDown)));
    pad.left = {};
    pad.buttons = arisa::provider::Buttons{ arisa::provider::Button::right_sl, arisa::provider::Button::right_sr };
    CHECK(akira::app::arisa::PadCapture::bitsOf(pad) == (bits(SwitchButton::RightSL) | bits(SwitchButton::RightSR)));
}
