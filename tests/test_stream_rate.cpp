#include "play/stream_rate.hpp"

#include <chrono>

#include "test_util.hpp"

using akira::play::StreamRate;
using namespace std::chrono_literals;

namespace {

class Arrivals {
public:
    auto play(int frames, std::chrono::microseconds apart, std::uint32_t chosen) -> std::uint32_t
    {
        std::uint32_t found = 0;
        for (int frame = 0; frame < frames; ++frame)
        {
            now += apart;
            found = rate.arrived(now, chosen);
        }
        return found;
    }

private:
    StreamRate rate;
    StreamRate::Clock::time_point now{ 1s };
};

}

TEST(stream_rate_trusts_the_setting_until_the_stream_says_otherwise)
{
    Arrivals same;
    CHECK_EQ(same.play(1, 16'667us, 30), 30u);
    CHECK_EQ(same.play(600, 33'333us, 30), 30u);
    Arrivals full;
    CHECK_EQ(full.play(600, 16'667us, 60), 60u);
}

TEST(stream_rate_follows_a_host_whose_rate_differs_from_the_setting)
{
    Arrivals fast;
    CHECK_EQ(fast.play(130, 16'667us, 30), 60u);
    Arrivals slow;
    CHECK_EQ(slow.play(130, 33'333us, 60), 30u);
}

TEST(stream_rate_ignores_a_short_hiccup_and_a_pause)
{
    Arrivals arrivals;
    CHECK_EQ(arrivals.play(300, 16'667us, 60), 60u);
    CHECK_EQ(arrivals.play(30, 33'333us, 60), 60u);
    CHECK_EQ(arrivals.play(120, 16'667us, 60), 60u);
    CHECK_EQ(arrivals.play(3, 5'000'000us, 60), 60u);
}
