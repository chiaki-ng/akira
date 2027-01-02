#include "test_util.hpp"

#include <netdb.h>

#include <optional>
#include <thread>

#include "network/resolver_hook.hpp"
#include "network/sony_gate.hpp"

using akira::network::ResolverHook;
using akira::network::SonyGate;

namespace {

class ClosedGate {
public:
    ClosedGate() { SonyGate::close(true); }
    ~ClosedGate() { SonyGate::close(false); }
    ClosedGate(const ClosedGate&) = delete;
    ClosedGate& operator=(const ClosedGate&) = delete;
};

}

TEST(sony_gate_lets_everything_through_while_open)
{
    SonyGate::close(false);
    CHECK(!SonyGate::refuses("m.np.playstation.com"));
    CHECK(!SonyGate::refusesUrl("https://ca.account.sony.com/api/authz/v3/oauth/token"));
}

TEST(sony_gate_refuses_every_sony_host_while_closed)
{
    const ClosedGate closed;
    CHECK(SonyGate::refuses("m.np.playstation.com"));
    CHECK(SonyGate::refuses("PSNOW.PlayStation.COM"));
    CHECK(SonyGate::refuses("psnow.playstation.com."));
    CHECK(SonyGate::refuses("remoteplay.dl.playstation.net"));
    CHECK(SonyGate::refuses("auth.api.sonyentertainmentnetwork.com"));
    CHECK(SonyGate::refuses("ca.account.sony.com"));
    CHECK(SonyGate::refusesUrl("https://ca.account.sony.com/api/authz/v3/oauth/token"));
    CHECK(SonyGate::refusesUrl("wss://user:secret@m.np.playstation.com:443/np/push?x=1"));
    CHECK(SonyGate::refusesUrl("https://WEB.NP.PLAYSTATION.COM#frag"));
    CHECK(SonyGate::refusesUrl("m.np.playstation.com/api"));
}

TEST(sony_gate_leaves_other_hosts_alone_while_closed)
{
    const ClosedGate closed;
    CHECK(!SonyGate::refuses("api.github.com"));
    CHECK(!SonyGate::refuses("notplaystation.com"));
    CHECK(!SonyGate::refuses("playstation.com.example.org"));
    CHECK(!SonyGate::refuses(""));
    CHECK(!SonyGate::refusesUrl("https://example.com/playstation.com"));
    CHECK(!SonyGate::refusesUrl("https://example.com/?next=https://m.np.playstation.com"));
    CHECK(!SonyGate::refusesUrl("http://192.168.1.13:9295/sie/ps5/rp/sess/rgst"));
    CHECK(!SonyGate::refusesUrl("https://[fe80::1]:8443/playstation.com"));
}

TEST(sony_gate_pass_lets_only_its_own_thread_make_sony_requests)
{
    const ClosedGate closed;
    constexpr auto url = "https://ca.account.sony.com/api/authz/v3/oauth/token";
    {
        const SonyGate::Pass pass;
        CHECK(!SonyGate::refusesUrl(url));
        bool refusedElsewhere = false;
        std::thread([&refusedElsewhere] { refusedElsewhere = SonyGate::refusesUrl(url); }).join();
        CHECK(refusedElsewhere);
    }
    CHECK(SonyGate::refusesUrl(url));
}

TEST(resolver_hook_resolves_sony_names_on_a_worker_while_a_pass_is_held)
{
    const ClosedGate closed;
    std::optional<SonyGate::Pass> first(std::in_place);
    std::optional<SonyGate::Pass> second(std::in_place);
    const auto refusedOnWorker = [] {
        bool refused = false;
        std::thread([&refused] {
            addrinfo* result = nullptr;
            refused = ResolverHook::getaddrinfo("ca.account.sony.com", "443", nullptr, &result).has_value();
        }).join();
        return refused;
    };
    CHECK(!refusedOnWorker());
    first.reset();
    CHECK(!refusedOnWorker());
    second.reset();
    CHECK(refusedOnWorker());
}

TEST(resolver_hook_never_resolves_a_sony_name_while_closed)
{
    const ClosedGate closed;
    addrinfo* result = nullptr;
    const auto refused = ResolverHook::getaddrinfo("m.np.playstation.com", "443", nullptr, &result);
    REQUIRE(refused.has_value());
    CHECK_EQ(*refused, EAI_NONAME);
    CHECK(result == nullptr);
    CHECK(!ResolverHook::getaddrinfo("api.github.com", "443", nullptr, &result).has_value());
}

TEST(resolver_hook_passes_sony_names_on_while_open)
{
    SonyGate::close(false);
    addrinfo* result = nullptr;
    CHECK(!ResolverHook::getaddrinfo("m.np.playstation.com", "443", nullptr, &result).has_value());
}
