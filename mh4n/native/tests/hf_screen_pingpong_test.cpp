// Heavenfall (B248): the top screen's target does not ping-pong at 1x (hf_screen_pingpong.h); at other scales, and
// every other target at any scale, does as before, and MH4N_SCREEN_PINGPONG_1X=1 brings it back at 1x.
#include <doctest/doctest.h>

#include "gpu/native/hf_screen_pingpong.h"

using mh4n::AxisScale;
using mh4n::RenderScale;
using mh4n::gpu::native::hf::PingPongAllowed;

TEST_CASE("hf_screen_pingpong: a screen target at 1x does not ping-pong") {
    CHECK_FALSE(PingPongAllowed(/*screen=*/true, /*scale=*/RenderScale::Whole(1), /*as_before=*/false));
}

TEST_CASE("hf_screen_pingpong: a screen target above 1x ping-pongs as before") {
    for (mh4n::u32 times = 2; times <= 10; ++times) {
        CHECK(PingPongAllowed(true, RenderScale::Whole(times), false));
    }
}

// Catches "above 1x" taken as a whole number of times above 1: 1.125x, 4.5x and a phone's 6 x 4.5 are scaled targets
// too, and one axis above 1x is enough.
TEST_CASE("hf_screen_pingpong: a screen target at a fraction, or above 1x on one axis only, ping-pongs as before") {
    CHECK(PingPongAllowed(true, RenderScale::Eighths(9), false));
    CHECK(PingPongAllowed(true, RenderScale::Eighths(36), false));
    CHECK(PingPongAllowed(true, RenderScale::FromScreen(AxisScale{48}, AxisScale{36}), false));
    CHECK(PingPongAllowed(true, RenderScale{AxisScale{8}, AxisScale{9}}, false));
}

TEST_CASE("hf_screen_pingpong: other targets ping-pong at every scale") {
    for (mh4n::u32 n = mh4n::kScaleEighthsMin; n <= mh4n::kScaleEighthsMax; ++n) {
        CHECK(PingPongAllowed(false, RenderScale::Eighths(n), false));
    }
}

TEST_CASE("hf_screen_pingpong: MH4N_SCREEN_PINGPONG_1X=1 is as before") {
    CHECK(PingPongAllowed(true, RenderScale::Whole(1), true));
}
