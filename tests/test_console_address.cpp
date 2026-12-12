#include "test_util.hpp"

#include "consoles/console_address.hpp"

using akira::consoles::ConsoleAddress;

TEST(console_address_accepts_ipv4_and_names)
{
    CHECK(ConsoleAddress::parse("192.168.1.20").has_value());
    CHECK(ConsoleAddress::parse("0.0.0.0").has_value());
    CHECK(ConsoleAddress::parse("ps5.home.example").has_value());
    CHECK(ConsoleAddress::parse("my-ps5.lan").has_value());
    CHECK_EQ(ConsoleAddress::parse("10.0.0.7")->text(), std::string("10.0.0.7"));
}

TEST(console_address_accepts_ddns_names)
{
    CHECK(ConsoleAddress::parse("myhome.ddns.net").has_value());
    CHECK(ConsoleAddress::parse("Home-PS5.duckdns.org").has_value());
    CHECK(ConsoleAddress::parse("1.2.3.4a").has_value());
    CHECK(ConsoleAddress::parse("ps5.x" + std::string(62, 'a') + ".org").has_value());
}

TEST(console_address_checks_each_label)
{
    CHECK(!ConsoleAddress::parse("ps5-.lan").has_value());
    CHECK(!ConsoleAddress::parse("home.-ps5.lan").has_value());
    CHECK(!ConsoleAddress::parse("home..lan").has_value());
    CHECK(!ConsoleAddress::parse("home_ps5.lan").has_value());
    CHECK(!ConsoleAddress::parse("ps5.lan:9295").has_value());
    CHECK(!ConsoleAddress::parse("ps5." + std::string(64, 'a') + ".org").has_value());
    CHECK(!ConsoleAddress::parse("ps5.lan.123").has_value());
    CHECK(!ConsoleAddress::parse("fe80::1").has_value());
}

TEST(console_address_rejects_malformed)
{
    CHECK(!ConsoleAddress::parse("").has_value());
    CHECK(!ConsoleAddress::parse("192.168.50.266").has_value());
    CHECK(!ConsoleAddress::parse("192.168.1").has_value());
    CHECK(!ConsoleAddress::parse("localhost").has_value());
    CHECK(!ConsoleAddress::parse(".example.com").has_value());
    CHECK(!ConsoleAddress::parse("example.com.").has_value());
    CHECK(!ConsoleAddress::parse("-ps5.lan").has_value());
    CHECK(!ConsoleAddress::parse("ps5 lan.com").has_value());
    CHECK(!ConsoleAddress::parse(std::string(254, 'a') + ".com").has_value());
}

TEST(console_address_bounds_each_octet)
{
    CHECK(!ConsoleAddress::parse("192.168.1." + std::string(40, '9')).has_value());
    CHECK(!ConsoleAddress::parse("4294967296.1.1.1").has_value());
    CHECK(!ConsoleAddress::parse("-1.2.3.4").has_value());
    CHECK(!ConsoleAddress::parse("1.2.-3.4").has_value());
    CHECK(!ConsoleAddress::parse("1..2.3").has_value());
    CHECK(!ConsoleAddress::parse("1.2.3.").has_value());
    CHECK(!ConsoleAddress::parse("010.001.0.07").has_value());
    CHECK(!ConsoleAddress::parse("000000000000000000001.2.3.4").has_value());
    CHECK(ConsoleAddress::parse("10.0.0.0").has_value());
    CHECK(!ConsoleAddress::parse("256.1.1.1").has_value());
    CHECK(!ConsoleAddress::parse("1.1.1.256").has_value());
    CHECK(ConsoleAddress::parse("255.255.255.255").has_value());
}
