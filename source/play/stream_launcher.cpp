#include "play/stream_launcher.hpp"

#include "accounts/account_settings.hpp"
#include "consoles/host.hpp"
#include "log/log.hpp"
#include "platform/factory.hpp"
#include "play/chiaki_core.hpp"
#include "play/input_manager.hpp"
#include "play/rumble_profile.hpp"
#include "play/net_coop_relay.hpp"
#include "play/session.hpp"
#include "play/stream_preferences.hpp"

namespace akira::play {

StreamLauncher::StreamLauncher(Session& session, platform::PlatformFactory& platform,
    const StreamPreferences& preferences, const accounts::AccountSettings& accounts, app::UiDispatcher& dispatcher,
    ChiakiCore& core)
    : session(session)
    , platform(platform)
    , preferences(preferences)
    , accounts(accounts)
    , dispatcher(dispatcher)
    , core(core)
{
}

auto StreamLauncher::pictureOf(const libchiaking::play::Picture& picture) -> Picture
{
    return Picture{
        .width = static_cast<int>(picture.width()),
        .height = static_cast<int>(picture.height()),
        .fps = static_cast<int>(picture.fps()),
        .bitrate = static_cast<int>(picture.bitrate_kbps()),
        .hevc = picture.codec() != libchiaking::media::VideoCodec::h264,
    };
}

void StreamLauncher::applyPadProfile()
{
    session.applyRumbleProfile(platform.pads().primaryRumbleProfile());
}

auto StreamLauncher::open(consoles::Host& host, std::weak_ptr<ConnectionListener> listener, libchiaking::play::ConsoleHandover handover,
    const std::string& context) -> std::expected<std::shared_ptr<Connection>, Failure>
{
    auto* signedIn = core.accounts();
    auto player = signedIn ? signedIn->activeUser() : nullptr;
    const auto& console = host.getConsole();
    Connection::Starter starter;
    Picture picture;
    if (!player || !console)
        return std::unexpected(Failure::NotRegistered);
    auto chosen = preferences.forConsole(host);
    if (!chosen)
        return std::unexpected(Failure::NoPreferences);
    chosen->handover = handover;
    if (NetCoopRelay::instance().role() == CoopRole::Host) {
        const auto base_pic = chosen->picture.on_console(console->generation());
        const uint32_t coop_h = NetCoopRelay::instance().coopResolution720p() ? 720 : 1080;
        if (auto coop_pic = libchiaking::play::PictureRequest::create(coop_h, base_pic.fps(), base_pic.bitrate_kbps(), base_pic.codec())) {
            chosen->picture = *coop_pic;
        }
    }
    picture = pictureOf(chosen->picture.on_console(console->generation()));
    starter = Connection::consoleStarter(console, player, *chosen,
        host.isRemote() ? libchiaking::consoles::Route::internet : libchiaking::consoles::Route::home);

    log::info("StreamView: requesting {}x{} at {} fps, {} kbps, {}", picture.width, picture.height, picture.fps,
        picture.bitrate, picture.hevc ? "HEVC" : "H.264");
    session.setRequestedProfile(picture.width, picture.height, picture.fps, picture.bitrate, picture.hevc);

    applyPadProfile();
    if (InputManager* input = session.getInputManager())
        input->setTargetPS5(host.isPS5());

    if (!session.initAVCodec(picture.hevc, host.isPS5(), picture.width, picture.height))
        return std::unexpected(Failure::Codec);
    if (!session.initVideo(picture.width, picture.height))
        return std::unexpected(Failure::Video);

    session.setConnectionContext(context);

    auto connection = std::make_shared<Connection>(session, std::move(listener), host.isPS5(), platform, accounts,
        dispatcher, core);
    if (!connection->open(std::move(starter)))
        return std::unexpected(Failure::Worker);
    return connection;
}

}
