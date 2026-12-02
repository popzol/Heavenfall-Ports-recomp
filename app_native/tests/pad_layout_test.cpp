// Host tests of pad_layout.h (B305: which axes of a generic controller are its right stick): plain C++17, no framework.
// Build and run: app_native/tests/run_tests.sh
#include <cstdio>

#include "../pad_layout.h"

static int failures = 0;
#define CHECK(cond)                                                         \
    do {                                                                    \
        if (!(cond)) {                                                      \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            ++failures;                                                     \
        }                                                                   \
    } while (0)

using padlayout::Watch;

// n frames with the same four readings (q = SDL's right stick, p = SDL's triggers)
static void hold(Watch& w, int n, int qx, int qy, int px, int py) {
    for (int i = 0; i < n; i++) w.feed(qx, qy, px, py);
}

// A generic pad: the right stick on Z / RZ, which SDL takes for the triggers, and RX / RY, which SDL takes for the right
// stick, resting at the low end as triggers do. Its right stick turned no camera (B305).
static void generic_pad_with_triggers_on_rx_ry() {
    Watch w;
    hold(w, 100, 0, 0, 0, 0);  // (nothing sent yet: every axis reads 0)
    CHECK(!w.swapped);
    hold(w, padlayout::kHoldFrames - 1, -32768, -32768, 0, 0);
    CHECK(!w.swapped);  // (not long enough)
    w.feed(-32768, -32768, 0, 0);
    CHECK(w.swapped && w.triggers_on_q);
}

// An Xbox-style pad (right stick on RX / RY, triggers on Z / RZ at rest at the low end): SDL's map is right
static void xbox_pad_is_left_as_it_is() {
    Watch w;
    hold(w, 500, 0, 0, -32768, -32768);
    CHECK(!w.swapped);
    for (int i = 0; i < 200; i++) w.feed(i * 100 - 10000, -i * 90, -32768 + i * 300, -32768);  // (stick moved, a trigger pulled)
    hold(w, 100, 0, 0, 32767, -32768);  // (a trigger held)
    hold(w, 100, 0, 0, 0, 0);           // (halfway, for a moment: the stick never moved)
    CHECK(!w.swapped);
}

// The same, with the stick pushed into a corner as the triggers rest: a pad of the right map must not change
static void xbox_pad_with_the_stick_in_a_corner() {
    Watch w;
    hold(w, 300, 0, 0, -32768, -32768);
    for (int i = 1; i <= 30; i++) w.feed(-1100 * i, -1100 * i, -32768, -32768);  // (the stick pushed to the corner)
    hold(w, 300, -32768, -32768, -32768, -32768);
    CHECK(!w.swapped);
    hold(w, 300, -32768, -32768, 5000, 5000);  // (and the triggers half pulled: SDL's map stays)
    CHECK(!w.swapped);
}

// A pad that is already in a corner or a trigger pulled before the pad was first read: the first check stays out of it
static void a_pair_that_left_the_low_end_is_a_stick() {
    Watch w;
    hold(w, 5, 0, 0, 0, 0);
    hold(w, 3, -32768, 4000, 0, 0);  // (one axis only moved)
    hold(w, 100, -32768, -32768, 0, 0);
    CHECK(!w.swapped);
}

// A pad that lists RX / RY and sends nothing on them (its triggers are buttons): its stick on Z / RZ, which SDL calls the
// triggers, swings and comes back to the middle; the pair SDL calls the right stick never moved
static void generic_pad_with_dummy_rx_ry() {
    Watch w;
    hold(w, 50, 0, 0, 0, 0);
    for (int i = 0; i < 20; i++) w.feed(0, 0, 100 + i * 1500, 0);  // (the stick pushed right)
    CHECK(!w.swapped);
    for (int i = 0; i < 30; i++) w.feed(0, 0, 30000 - i * 2000, 0);  // (and back through the middle)
    hold(w, 10, 0, 0, -30000, 0);                                      // (left)
    CHECK(!w.swapped);  // (it has not come back to rest yet)
    hold(w, padlayout::kHoldFrames, 0, 0, 200, -100);
    CHECK(w.swapped && !w.triggers_on_q);
}

// A trigger pulled all the way and let go (it rests at the low end): never a stick, with the other pair untouched
static void pulled_trigger_is_no_stick() {
    Watch w;
    hold(w, 10, 0, 0, -32768, -32768);
    for (int i = 0; i < 40; i++) w.feed(0, 0, -32768 + i * 1700, -32768);
    hold(w, 60, 0, 0, 5000, -32768);  // (held halfway)
    CHECK(!w.swapped);
    for (int i = 0; i < 40; i++) w.feed(0, 0, 32767 - i * 1700, -32768);
    hold(w, 60, 0, 0, -32768, -32768);
    CHECK(!w.swapped);
}

// A trigger that rests in the middle of its axis and is only ever pulled one way is no stick either
static void half_range_trigger_is_no_stick() {
    Watch w;
    hold(w, 10, 0, 0, 0, 0);
    for (int i = 0; i < 40; i++) w.feed(0, 0, i * 800, 0);
    hold(w, 60, 0, 0, 0, 0);
    CHECK(!w.swapped);
}

// Once the right stick has moved the other pair cannot be a dummy: no swap by the second check (the first can still be met)
static void a_moved_right_stick_stops_the_second_check() {
    Watch w;
    w.feed(9000, 0, 0, 0);
    for (int i = 0; i < 30; i++) w.feed(0, 0, 20000 - i * 1400, 0);
    hold(w, 40, 0, 0, 0, 0);
    CHECK(!w.swapped);
}

static void trigger_reading() {
    CHECK(padlayout::trigger_of(-32768) == 0);
    CHECK(padlayout::trigger_of(32767) == 32767);
    CHECK(padlayout::trigger_of(0) > 16000 && padlayout::trigger_of(0) < 16500);
}

// The map of a joystick SDL has none for: the right stick only when the pad has four axes, the triggers at six
static void auto_map_by_axes() {
    const std::string two = padlayout::auto_mapping("0300aabb", "Pad", 2, "Android");
    CHECK(two.find("leftx:a0,lefty:a1,") != std::string::npos);
    CHECK(two.find("rightx") == std::string::npos && two.find("lefttrigger") == std::string::npos);
    const std::string four = padlayout::auto_mapping("0300aabb", "Pad", 4, "Android");
    CHECK(four.find("rightx:a2,righty:a3,") != std::string::npos && four.find("lefttrigger") == std::string::npos);
    const std::string six = padlayout::auto_mapping("0300aabb", "D3, Pad\n", 6, "Android");
    CHECK(six.find("lefttrigger:a4,righttrigger:a5,") != std::string::npos);
    CHECK(six.rfind("0300aabb,D3  Pad ,a:b0,", 0) == 0);       // (the name's comma and line end gone)
    CHECK(six.find("platform:Android,") == six.size() - 17);   // (last)
    CHECK(padlayout::auto_mapping("g", "", 4, "Android").find(",Controller,") != std::string::npos);
}

int main() {
    auto_map_by_axes();
    generic_pad_with_triggers_on_rx_ry();
    xbox_pad_is_left_as_it_is();
    xbox_pad_with_the_stick_in_a_corner();
    a_pair_that_left_the_low_end_is_a_stick();
    generic_pad_with_dummy_rx_ry();
    pulled_trigger_is_no_stick();
    half_range_trigger_is_no_stick();
    a_moved_right_stick_stops_the_second_check();
    trigger_reading();
    std::printf("pad_layout_test: %d failure(s)\n", failures);
    return failures;
}
