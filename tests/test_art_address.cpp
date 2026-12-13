#include "test_util.hpp"

#include "art/address.hpp"

#include <string>

using akira::art::Address;
using akira::art::Kind;

namespace {

const std::string ps4Icon = "https://image.api.playstation.com/trophy/np/NPWR00001_00_00/icon.PNG";
const std::string cover = "https://image.api.playstation.com/vulcan/ap/rnd/cover.png";
const std::string ps5Icon = "https://psnobj.prod.dl.playstation.net/psnobj/NPWR00002_00/icon.png";

}

TEST(art_address_boxes_a_trophy_icon)
{
    const Address address(ps4Icon, Kind::trophy_icon);
    CHECK_EQ(address.url(), ps4Icon + "?w=240&h=240");
    CHECK(address.kind() == Kind::trophy_icon);
}

TEST(art_address_bounds_store_art_by_width)
{
    CHECK_EQ(Address(cover, Kind::cover).url(), cover + "?w=440");
    CHECK_EQ(Address(cover, Kind::backdrop).url(), cover + "?w=1280");
    CHECK_EQ(Address(cover, Kind::logo).url(), cover + "?w=640");
    CHECK_EQ(Address(cover, Kind::banner_background).url(), cover + "?w=1920");
    CHECK_EQ(Address(cover, Kind::banner_hero).url(), cover + "?w=1440");
    CHECK_EQ(Address(cover, Kind::banner_logo).url(), cover + "?w=1024");
}

TEST(art_address_leaves_unsized_kinds_and_other_hosts_alone)
{
    CHECK_EQ(Address(cover, Kind::avatar).url(), cover);
    CHECK_EQ(Address(cover, Kind::rating_icon).url(), cover);
    CHECK_EQ(Address(ps5Icon, Kind::trophy_icon).url(), ps5Icon);
    CHECK_EQ(Address("https://example.com/logo.png", Kind::project_logo).url(), std::string("https://example.com/logo.png"));
    CHECK(Address("", Kind::cover).empty());
}

TEST(art_address_sizes_an_address_once)
{
    const Address once(ps4Icon, Kind::trophy_icon);
    CHECK(Address(once.url(), Kind::trophy_icon) == once);
}
