#include "play/repeat_detector.hpp"

#include <algorithm>
#include <array>
#include <cstdint>

#include "test_util.hpp"

using akira::play::RepeatDetector;
using Picture = RepeatDetector::Picture;

namespace {

class MovingPicture {
public:
    auto at(int position, int noise = 0) const -> std::array<std::uint8_t, 576>
    {
        std::array<std::uint8_t, 576> samples{};
        for (std::size_t index = 0; index < samples.size(); ++index)
            samples[index] = static_cast<std::uint8_t>(60 + (index * 37 + static_cast<std::size_t>(position) * 11) % 120
                + (noise != 0 && index % 4 == 0 ? 1 : 0));
        return samples;
    }
};

}

TEST(repeats_are_found_when_every_picture_comes_twice)
{
    RepeatDetector detector;
    const MovingPicture picture;
    int repeated = 0;
    for (int frame = 0; frame < 240; ++frame)
        repeated += detector.sees(picture.at(frame / 2, frame % 2)) == Picture::repeated ? 1 : 0;
    CHECK(detector.halved());
    CHECK(repeated >= 118);
}

TEST(repeats_are_not_found_in_a_full_rate_or_still_stream)
{
    const MovingPicture picture;
    RepeatDetector moving;
    RepeatDetector still;
    for (int frame = 0; frame < 240; ++frame)
    {
        CHECK(moving.sees(picture.at(frame)) == Picture::fresh);
        static_cast<void>(still.sees(picture.at(0)));
    }
    CHECK(!moving.halved());
    CHECK(!still.halved());
}

TEST(repeats_are_forgotten_when_the_game_speeds_up)
{
    RepeatDetector detector;
    const MovingPicture picture;
    for (int frame = 0; frame < 120; ++frame)
        static_cast<void>(detector.sees(picture.at(frame / 2)));
    REQUIRE(detector.halved());
    for (int frame = 60; frame < 90; ++frame)
        static_cast<void>(detector.sees(picture.at(frame)));
    CHECK(!detector.halved());
}

TEST(repeats_that_look_new_never_add_a_second_picture)
{
    RepeatDetector detector;
    const MovingPicture picture;
    for (int frame = 0; frame < 120; ++frame)
        static_cast<void>(detector.sees(picture.at(frame / 2)));
    REQUIRE(detector.halved());
    int kept = 0;
    for (int frame = 120; frame < 240; ++frame)
    {
        const bool changedByCompression = frame % 41 == 0;
        const Picture seen = detector.sees(picture.at(frame / 2 + (changedByCompression ? 1 : 0)));
        kept += seen == Picture::fresh ? 1 : 0;
    }
    CHECK(detector.halved());
    CHECK(kept >= 58 && kept <= 61);
}

TEST(repeats_keep_every_picture_when_one_comes_without_its_copy)
{
    RepeatDetector detector;
    const MovingPicture picture;
    for (int frame = 0; frame < 120; ++frame)
        static_cast<void>(detector.sees(picture.at(frame / 2)));
    CHECK(detector.sees(picture.at(60)) == Picture::fresh);
    CHECK(detector.sees(picture.at(61)) == Picture::repeated);
    CHECK(detector.sees(picture.at(61)) == Picture::fresh);
    CHECK(detector.sees(picture.at(62)) == Picture::repeated);
    CHECK(detector.sees(picture.at(62)) == Picture::fresh);
}

TEST(repeats_never_freeze_a_picture_whose_changes_are_too_small_to_sample)
{
    RepeatDetector detector;
    const MovingPicture picture;
    for (int frame = 0; frame < 120; ++frame)
        static_cast<void>(detector.sees(picture.at(frame / 2)));
    int skipped = 0;
    int longest = 0;
    for (int frame = 0; frame < 300; ++frame)
    {
        skipped = detector.sees(picture.at(60)) == Picture::fresh ? 0 : skipped + 1;
        longest = std::max(longest, skipped);
    }
    CHECK(detector.halved());
    CHECK_EQ(longest, 2);
}

TEST(repeats_go_back_to_showing_the_first_of_each_pair)
{
    RepeatDetector detector;
    const MovingPicture picture;
    for (int frame = 0; frame < 121; ++frame)
        static_cast<void>(detector.sees(picture.at(frame / 2)));
    int firsts = 0;
    for (int frame = 0; frame < 60; ++frame)
    {
        const bool first = frame % 2 == 0;
        const bool shown = detector.sees(picture.at(61 + frame / 2)) == Picture::fresh;
        firsts += frame >= 40 && first && shown ? 1 : 0;
    }
    CHECK_EQ(firsts, 10);
}

TEST(repeats_survive_a_burst_of_copies_that_look_new)
{
    RepeatDetector detector;
    const MovingPicture picture;
    for (int frame = 0; frame < 120; ++frame)
        static_cast<void>(detector.sees(picture.at(frame / 2)));
    for (int frame = 0; frame < 12; ++frame)
        static_cast<void>(detector.sees(picture.at(60 + frame)));
    CHECK(detector.halved());
}
