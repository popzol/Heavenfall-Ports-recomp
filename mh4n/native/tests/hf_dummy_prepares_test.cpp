// Heavenfall: the composer's dummies are prepared once a recording (hf_dummy_prepares.h): a dummy prepared in a
// recording is left out for the rest of it and prepared again in the next; a texture is never left out.
#include <doctest/doctest.h>

#include "gpu/native/hf_dummy_prepares.h"

using mh4n::gpu::native::DummyPrepares;

TEST_CASE("a dummy is prepared once a recording, a texture at every bind") {
    int cube = 0, shadow = 0, flat = 0, texture = 0;
    DummyPrepares d;
    d.SetDummies(&flat, &cube, &shadow);
    CHECK_FALSE(d.Prepared(&cube, 1));  // (never prepared)
    d.Mark(&cube, 1);
    d.Mark(&texture, 1);
    CHECK(d.Prepared(&cube, 1));
    CHECK_FALSE(d.Prepared(&flat, 1));
    CHECK_FALSE(d.Prepared(&texture, 1));
    CHECK_FALSE(d.Prepared(&cube, 2));  // the next recording prepares it again
    d.Mark(&cube, 2);
    CHECK(d.Prepared(&cube, 2));
    CHECK_FALSE(d.Prepared(nullptr, 2));
}

TEST_CASE("recording 0 and the largest number are not taken for prepared before a Mark") {
    int a = 0, b = 0, c = 0;
    DummyPrepares d;
    d.SetDummies(&a, &b, &c);
    CHECK_FALSE(d.Prepared(&a, 0));
    CHECK_FALSE(d.Prepared(&b, ~0ull - 1));
    d.Mark(&a, 0);
    CHECK(d.Prepared(&a, 0));
    d.SetDummies(&a, &b, &c);  // new dummies (or the same again): nothing prepared
    CHECK_FALSE(d.Prepared(&a, 0));
}

TEST_CASE("without dummies nothing is left out") {
    int a = 0;
    DummyPrepares d;
    d.Mark(&a, 1);
    CHECK_FALSE(d.Prepared(&a, 1));
    CHECK_FALSE(d.Prepared(nullptr, 1));
}
