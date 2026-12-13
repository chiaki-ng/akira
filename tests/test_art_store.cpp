#include "test_util.hpp"

#include "art/store.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>

namespace {

using akira::art::Kind;
using akira::art::Store;

class CacheRoot {
public:
    CacheRoot()
        : root(std::filesystem::temp_directory_path()
              / std::format("akira-art-{}-{}", std::chrono::steady_clock::now().time_since_epoch().count(), counter++))
    {
        std::filesystem::create_directories(root);
    }

    ~CacheRoot()
    {
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }

    CacheRoot(const CacheRoot&) = delete;
    CacheRoot& operator=(const CacheRoot&) = delete;

    auto art() const -> std::filesystem::path { return root / "cache" / "art"; }
    auto trophies() const -> std::filesystem::path { return root / "cache" / "trophies" / "icons"; }

private:
    static inline std::atomic<int> counter{ 0 };
    std::filesystem::path root;
};

const std::string trophyIcon = "https://image.api.playstation.com/trophy/np/NPWR00001_00/icon.png";
const std::string cover = "https://image.api.playstation.com/vulcan/cover.png";
const Store::Bytes trophyBytes{ std::byte{ 1 }, std::byte{ 2 }, std::byte{ 3 } };
const Store::Bytes coverBytes{ std::byte{ 4 }, std::byte{ 5 }, std::byte{ 6 }, std::byte{ 7 } };

}

TEST(art_store_finds_a_trophy_icon_for_an_art_lookup)
{
    CacheRoot root;
    Store cache(root.art(), root.trophies());
    cache.keep(Kind::trophy_icon, trophyIcon, trophyBytes);
    const auto found = cache.find(trophyIcon);
    REQUIRE(found.has_value());
    CHECK(*found == trophyBytes);
}

TEST(art_store_reads_either_shelf_from_disk_after_a_restart)
{
    CacheRoot root;
    {
        Store cache(root.art(), root.trophies());
        cache.keep(Kind::trophy_icon, trophyIcon, trophyBytes);
        cache.keep(Kind::cover, cover, coverBytes);
    }
    Store reopened(root.art(), root.trophies());
    CHECK(reopened.find(trophyIcon) == std::optional(trophyBytes));
    CHECK(reopened.find(cover) == std::optional(coverBytes));
}

TEST(art_store_trophy_flush_keeps_cloud_covers)
{
    CacheRoot root;
    Store cache(root.art(), root.trophies());
    cache.keep(Kind::trophy_icon, trophyIcon, trophyBytes);
    cache.keep(Kind::cover, cover, coverBytes);
    cache.clear(Kind::trophy_icon);
    CHECK(!cache.find(trophyIcon).has_value());
    CHECK(cache.find(cover) == std::optional(coverBytes));
    CHECK(std::filesystem::exists(root.art()));
    Store reopened(root.art(), root.trophies());
    CHECK(reopened.find(cover) == std::optional(coverBytes));
}

TEST(art_store_limits_each_shelf_like_before)
{
    CHECK(Store::itemLimit(Kind::trophy_icon) == 2u * 1024u * 1024u);
    CHECK(Store::itemLimit(Kind::cover) == 4u * 1024u * 1024u);
    CHECK(Store::itemLimit(Kind::banner_background) == 4u * 1024u * 1024u);
}
