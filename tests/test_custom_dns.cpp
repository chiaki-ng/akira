#include "test_util.hpp"
#include "network/custom_dns.hpp"

using akira::network::CustomDns;

TEST(custom_dns_matches_sony_domains_and_subdomains)
{
    CHECK(CustomDns::isSonyHost("auth.api.sonyentertainmentnetwork.com"));
    CHECK(CustomDns::isSonyHost("m.np.playstation.com"));
    CHECK(CustomDns::isSonyHost("remoteplay.dl.playstation.net"));
    CHECK(CustomDns::isSonyHost("ca.account.sony.com"));
    CHECK(CustomDns::isSonyHost("playstation.com"));
    CHECK(CustomDns::isSonyHost("psnow.playstation.com."));
}

TEST(custom_dns_leaves_other_names_to_the_system)
{
    CHECK(!CustomDns::isSonyHost("nintendo.net"));
    CHECK(!CustomDns::isSonyHost("api.github.com"));
    CHECK(!CustomDns::isSonyHost("notplaystation.com"));
    CHECK(!CustomDns::isSonyHost("playstation.com.evil.example"));
    CHECK(!CustomDns::isSonyHost("192.168.1.10"));
    CHECK(!CustomDns::isSonyHost("localhost"));
    CHECK(!CustomDns::isSonyHost(""));
}

TEST(custom_dns_has_built_in_servers)
{
    CHECK(libchiaking::platform::to_string(CustomDns::DefaultServers[0]) == "1.1.1.1");
    CHECK(libchiaking::platform::to_string(CustomDns::DefaultServers[1]) == "8.8.8.8");
}
