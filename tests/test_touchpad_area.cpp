#include "test_util.hpp"

#include "play/touchpad_area.hpp"

using akira::play::TouchpadArea;

TEST(touchpad_area_maps_the_screen_onto_each_console_pad)
{
    const TouchpadArea ps4 = TouchpadArea::forConsole(false);
    const TouchpadArea ps5 = TouchpadArea::forConsole(true);
    CHECK(ps4 == TouchpadArea::dualShock4());
    CHECK(ps5 == TouchpadArea::dualSense());

    CHECK(ps4.fromScreen(1280, 720, 1280, 720) == (TouchpadArea::Point{ 1920, 941 }));
    CHECK(ps5.fromScreen(1280, 720, 1280, 720) == (TouchpadArea::Point{ 1919, 1079 }));
    CHECK(ps4.fromScreen(640, 360, 1280, 720) == (TouchpadArea::Point{ 960, 470 }));
    CHECK(ps5.fromScreen(640, 360, 1280, 720) == (TouchpadArea::Point{ 959, 539 }));
    CHECK(ps5.fromScreen(0, 0, 1280, 720) == (TouchpadArea::Point{ 0, 0 }));
}

TEST(touchpad_area_swipes_across_each_console_pad)
{
    const TouchpadArea ps4 = TouchpadArea::dualShock4();
    const TouchpadArea ps5 = TouchpadArea::dualSense();

    CHECK(ps4.swipe(0) == (TouchpadArea::Stroke{ 960, 942, 960, 0 }));
    CHECK(ps4.swipe(1) == (TouchpadArea::Stroke{ 960, 0, 960, 942 }));
    CHECK(ps4.swipe(2) == (TouchpadArea::Stroke{ 1920, 471, 0, 471 }));
    CHECK(ps4.swipe(3) == (TouchpadArea::Stroke{ 0, 471, 1920, 471 }));

    CHECK(ps5.swipe(0) == (TouchpadArea::Stroke{ 959, 1079, 959, 0 }));
    CHECK(ps5.swipe(1) == (TouchpadArea::Stroke{ 959, 0, 959, 1079 }));
    CHECK(ps5.swipe(2) == (TouchpadArea::Stroke{ 1919, 539, 0, 539 }));
    CHECK(ps5.swipe(3) == (TouchpadArea::Stroke{ 0, 539, 1919, 539 }));
}
