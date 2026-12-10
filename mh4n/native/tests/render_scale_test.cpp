// The internal resolution in eighths (mh4n/render_scale.h): the one mapping between PICA pixels and host pixels that
// every pass uses, so that a fraction such as 4.5x loads, draws, copies and reads back the same pixels; at whole scales
// it is exactly the old `g * N`.
#include <doctest/doctest.h>

#include <string>

#include "mh4n/render_scale.h"

using mh4n::AxisScale;
using mh4n::RenderScale;
using mh4n::u32;

namespace {

// Every scale an axis can have, and PICA positions past the widest target (1024) and a little beyond.
constexpr u32 kLastPixel = 1100;

}  // namespace

TEST_CASE("render_scale: a whole scale maps exactly as g * N did") {
    for (u32 times = 1; times <= 10; ++times) {
        const AxisScale a{times * 8};
        int wrong = 0;
        for (u32 g = 0; g <= kLastPixel; ++g) {
            wrong += a.Host(g) != g * times;
            wrong += a.Middle(g) != g * times + times / 2;
            wrong += a.Guest(g * times + times - 1) != g;
            wrong += a.GuestEnd(g * times) != g;
        }
        CHECK_MESSAGE(wrong == 0, times << "x: " << wrong << " values differ from g * N");
    }
}

TEST_CASE("render_scale: every PICA pixel gets a run of whole host pixels, the runs tile the image without a gap") {
    for (u32 n = mh4n::kScaleEighthsMin; n <= mh4n::kScaleEighthsMax; ++n) {
        const AxisScale a{n};
        int bad = 0;
        for (u32 g = 0; g <= kLastPixel; ++g) {
            const u32 lo = a.Host(g), hi = a.Host(g + 1);
            bad += hi <= lo;                           // an empty run (never: n >= 8)
            bad += hi - lo > (n + 7) / 8;              // wider than the scale rounded up
            bad += a.Middle(g) < lo || a.Middle(g) >= hi;  // the readback's pixel outside the run
            for (u32 p = lo; p < hi; ++p) {
                bad += a.Guest(p) != g;  // each host pixel back to its PICA pixel
            }
            bad += a.GuestEnd(lo) != g;          // a run starting at the pixel's first host pixel starts at g
            bad += a.GuestEnd(hi) != g + 1;      // ... and one ending at its last, just after
            bad += a.Size(g, g + 7) != hi - lo + a.Size(g + 1, g + 7);
        }
        CHECK_MESSAGE(bad == 0, n << " eighths: " << bad << " bad runs");
    }
}

TEST_CASE("render_scale: the PICA's 8 x 8 tiles start on whole host pixels at every scale") {
    for (u32 n = mh4n::kScaleEighthsMin; n <= mh4n::kScaleEighthsMax; ++n) {
        const AxisScale a{n};
        for (u32 tile = 0; tile * 8 <= kLastPixel; ++tile) {
            REQUIRE(a.Host(tile * 8) == tile * n);  // exact: 8 PICA pixels are n host pixels
        }
    }
}

TEST_CASE("render_scale: a 1080-row screen at 4.5x, a 20:9 phone at 6 x 4.5") {
    const RenderScale at45 = RenderScale::Eighths(36);
    CHECK(at45.x.Host(240) == 1080);
    CHECK(at45.y.Host(400) == 1800);
    CHECK(at45.x.Host(1) == 4);  // the pixels alternate 4 and 5 wide
    CHECK(at45.x.Size(1, 2) == 5);
    CHECK(at45.Area(240, 400) == 1080u * 1800u);
    const RenderScale phone = RenderScale::FromScreen(AxisScale{48}, AxisScale{36});
    CHECK(phone.y.Host(400) == 2400);  // across: the target's height
    CHECK(phone.x.Host(240) == 1080);  // down: the target's width
    CHECK_FALSE(phone.IsUniform());
    CHECK_FALSE(phone.IsWhole());
    CHECK(RenderScale::Whole(5).IsWhole());
    CHECK(RenderScale::Whole(1).IsOne());
}

TEST_CASE("render_scale: --scale's text both ways") {
    CHECK(mh4n::RenderScaleText(RenderScale::Whole(5)) == "5");
    CHECK(mh4n::RenderScaleText(RenderScale::Eighths(36)) == "4.5");
    CHECK(mh4n::RenderScaleText(RenderScale::Eighths(39)) == "4.875");
    CHECK(mh4n::RenderScaleText(RenderScale::FromScreen(AxisScale{48}, AxisScale{36})) == "6x4.5");
    for (u32 across = mh4n::kScaleEighthsMin; across <= mh4n::kScaleEighthsMax; ++across) {
        for (u32 down : {8u, 36u, 39u, 80u}) {
            const RenderScale s = RenderScale::FromScreen(AxisScale{across}, AxisScale{down});
            const auto back = mh4n::ParseRenderScale(mh4n::RenderScaleText(s));
            REQUIRE(back.has_value());
            CHECK(*back == s);
        }
    }
    CHECK(mh4n::ParseRenderScale("6,4.5") == RenderScale::FromScreen(AxisScale{48}, AxisScale{36}));
    CHECK(mh4n::ParseRenderScale("4.8") == RenderScale::Eighths(38));  // to the nearest eighth (4.75)
    CHECK(mh4n::ParseRenderScale("10") == RenderScale::Whole(10));
    for (const char* wrong : {"", "0", "0.5", "11", "10.1", "-2", "4,", "x4", "4.5.5", "4e1", " 4", "abc"}) {
        CHECK_MESSAGE(!mh4n::ParseRenderScale(wrong).has_value(), "'" << wrong << "'");
    }
}
