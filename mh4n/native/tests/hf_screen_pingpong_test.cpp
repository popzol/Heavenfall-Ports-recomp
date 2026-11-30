// Heavenfall (B248): the top screen's target does not ping-pong at 1x (hf_screen_pingpong.h); at other scales, and
// every other target at any scale, does as before, and MH4N_SCREEN_PINGPONG_1X=1 brings it back at 1x.
#include <doctest/doctest.h>

#include "gpu/native/hf_screen_pingpong.h"

using mh4n::gpu::native::hf::PingPongAllowed;

TEST_CASE("hf_screen_pingpong: a screen target at 1x does not ping-pong") {
    CHECK_FALSE(PingPongAllowed(/*screen=*/true, /*scale=*/1, /*as_before=*/false));
}

TEST_CASE("hf_screen_pingpong: a screen target above 1x ping-pongs as before") {
    for (mh4n::u32 scale = 2; scale <= 10; ++scale) {
        CHECK(PingPongAllowed(true, scale, false));
    }
}

TEST_CASE("hf_screen_pingpong: other targets ping-pong at every scale") {
    for (mh4n::u32 scale = 1; scale <= 10; ++scale) {
        CHECK(PingPongAllowed(false, scale, false));
    }
}

TEST_CASE("hf_screen_pingpong: MH4N_SCREEN_PINGPONG_1X=1 is as before") {
    CHECK(PingPongAllowed(true, 1, true));
}
