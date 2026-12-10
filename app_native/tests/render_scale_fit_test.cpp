// Host tests of render_scale_fit.h (the 3D resolution fitted to the top screen as it is shown, on every screen shape, and
// the whole multiples as the app comes):
// plain C++17, no framework. Build and run: app_native/tests/run_tests.sh
#include <cstdio>

#include "../render_scale_fit.h"

static int failures = 0;
#define CHECK(cond)                                                         \
    do {                                                                    \
        if (!(cond)) {                                                      \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            ++failures;                                                     \
        }                                                                   \
    } while (0)

using mh4n::AxisScale;
using mh4n::RenderScale;

namespace {

// The top screen's picture fitted to a screen, as both platforms' layouts show it with the touch screen hidden (the
// largest it is shown at in a start): its shape is `aspect` (0: the picture's own), its width the game's.
struct Shown {
    double w, h;
    int picture_w;
};
Shown fit(double screen_w, double screen_h, float aspect, bool wide_render) {
    const int picture_w = render_picture_width(aspect, wide_render);
    const double shape = aspect > 0 ? aspect : picture_w / 240.0;
    const double h = std::min(screen_h, screen_w / shape);
    return {h * shape, h, picture_w};
}

// At 100 % an axis draws at least what is shown, but for 1 % of slack, and less than an eighth more (or it is at 1x
// or 10x).
bool fits(AxisScale a, double shown, int pixels) {
    const double drawn = pixels * a.Value();
    if (a.n == mh4n::kScaleEighthsMax) return drawn <= shown + pixels / 8.0;
    if (a.n == mh4n::kScaleEighthsMin) return drawn >= shown * 0.99 || shown <= pixels;
    return drawn >= shown * 0.99 && drawn < shown + pixels / 8.0;
}

}  // namespace

// The whole multiples drew a 1920x1080 screen at 5x, 1200 lines for 1080: 4.5x now, 1080 lines exactly.
static void a_1080_screen_is_drawn_at_4_5() {
    for (const bool wide : {true, false}) {
        const Shown s = fit(1920, 1080, 1920.0f / 1080.0f, wide);
        const RenderScale r = render_scale_fit(s.w, s.h, s.picture_w, 100);
        CHECK(r.Down().n == 36);
        CHECK(r.Down().Host(240) == 1080);
        if (wide) CHECK(r.IsUniform());  // (424 wide: 1908 for 1920, within the slack)
        else CHECK(r.Across().Host(400) >= 1920 - 20);  // (the console's 400 stretched to 16:9: wider than tall)
    }
    const Shown off = fit(1920, 1080, 0, true);  // (widescreen off: 5:3, 1800x1080)
    CHECK(render_scale_fit(off.w, off.h, off.picture_w, 100) == RenderScale::Eighths(36));
}

// A 20:9 phone with the 400-wide picture stretched to it: 6 across, 4.5 down (one whole multiple can't be both).
static void a_stretched_phone_gets_each_axis_its_own() {
    const Shown s = fit(2400, 1080, 2400.0f / 1080.0f, false);
    const RenderScale r = render_scale_fit(s.w, s.h, s.picture_w, 100);
    CHECK(r == RenderScale::FromScreen(AxisScale{48}, AxisScale{36}));
    CHECK(render_scale_label(r, false) == "6\xC3\x97" "4.5x");
    CHECK(render_scale_label(r, true) == "6\xC3\x97" "4,5x");
    const Shown w = fit(2400, 1080, 2400.0f / 1080.0f, true);  // (wide_render: 536 wide, one scale)
    CHECK(w.picture_w == 536);
    CHECK(render_scale_fit(w.w, w.h, w.picture_w, 100) == RenderScale::Eighths(36));
}

// Whole multiples stay what they were where the screen is one: 1440 lines 6x, 2160 9x, 720 3x; with wide_render's
// picture (424 wide at 16:9, 0.6 % narrower than the shape) too, on both axes: a 4K screen is 9x, not 9.125 x 9.
static void whole_screens_keep_their_multiple() {
    for (const double lines : {720.0, 1080.0, 1440.0, 2160.0}) {
        const Shown s = fit(lines * 16 / 9, lines, 16.0f / 9.0f, true);
        const RenderScale r = render_scale_fit(s.w, s.h, s.picture_w, 100);
        CHECK(r.IsUniform());
        CHECK(r.Down().Host(240) == static_cast<mh4n::u32>(lines));
    }
    CHECK(render_scale_fit(2400, 1440, 400, 100) == RenderScale::Whole(6));
    CHECK(render_scale_fit(3600, 2160, 400, 100) == RenderScale::Whole(9));
    CHECK(render_scale_fit(1200, 720, 400, 100) == RenderScale::Whole(3));
    CHECK(render_scale_label(RenderScale::Whole(5), true) == "5x");
}

// Every screen, shape and wide_render: at 100 % each axis fits what is shown; below it, the percent of that to the
// nearest eighth; 0 % the 3DS's own.
static void every_screen_and_shape_fits() {
    const double screens[][2] = {{1920, 1080}, {2400, 1080}, {2560, 1440}, {2560, 1080}, {1280, 800}, {1024, 768},
                                 {3840, 2160}, {1366, 768},  {1600, 720},  {2340, 1080}, {1920, 1200}, {800, 480},
                                 {5120, 1440}, {1280, 720},  {2960, 1848}, {720, 540}};
    for (const auto& screen : screens) {
        const float shapes[] = {static_cast<float>(screen[0] / screen[1]), 16.0f / 9.0f, 0.0f};
        for (const float shape : shapes) {
            for (const bool wide : {true, false}) {
                const Shown s = fit(screen[0], screen[1], shape, wide);
                const RenderScale full = render_scale_fit(s.w, s.h, s.picture_w, 100);
                const bool ok = fits(full.Across(), s.w, s.picture_w) && fits(full.Down(), s.h, 240);
                if (!ok) std::printf("  %gx%g shape %.3f wide %d: %s\n", screen[0], screen[1], shape, wide,
                                     render_scale_label(full, false).c_str());
                CHECK(ok);
                for (const int percent : {75, 50, 33}) {
                    const RenderScale part = render_scale_fit(s.w, s.h, s.picture_w, percent);
                    const double want_down = s.h / 240.0 * percent / 100.0;
                    const double got_down = part.Down().Value();
                    CHECK((got_down - want_down <= 1.0 / 16 + 1e-9 && want_down - got_down <= 1.0 / 16 + 1e-9) ||
                          part.Down().n == mh4n::kScaleEighthsMin);
                }
                CHECK(render_scale_fit(s.w, s.h, s.picture_w, 0).IsOne());
            }
        }
    }
}

// The lower percents at 1080 lines: 3.375x, 2.25x, 1.5x (the whole multiples gave 3x, 2x, 1x).
static void percents_at_1080() {
    CHECK(render_scale_fit(1800, 1080, 400, 75) == RenderScale::Eighths(27));
    CHECK(render_scale_fit(1800, 1080, 400, 50) == RenderScale::Eighths(18));
    CHECK(render_scale_fit(1800, 1080, 400, 33) == RenderScale::Eighths(12));
    CHECK(render_scale_fit(1200, 720, 400, 33) == RenderScale::Whole(1));  // (33 %: 1x on a 720-line screen, as before)
    CHECK(render_scale_label(RenderScale::Eighths(27), false) == "3.375x");
}

// The Adreno fix's 3x floor and a GPU's largest image, on each axis.
static void bounds_per_axis() {
    CHECK(render_scale_bound(RenderScale::Eighths(12), 24, 0) == RenderScale::Whole(3));
    CHECK(render_scale_bound(RenderScale::Eighths(36), 24, 32) == RenderScale::Whole(4));
    const RenderScale phone = RenderScale::FromScreen(AxisScale{48}, AxisScale{36});
    CHECK(render_scale_bound(phone, 8, 40) == RenderScale::FromScreen(AxisScale{40}, AxisScale{36}));
    CHECK(render_scale_bound(phone, 8, 0) == phone);
}

// wide_render's width: the shape's in whole tiles (16:9: 424), at most 1024; the console's 400 at 5:3 or narrower.
static void picture_widths() {
    CHECK(render_picture_width(16.0f / 9.0f, true) == 424);
    CHECK(render_picture_width(16.0f / 9.0f, false) == 400);
    CHECK(render_picture_width(400.0f / 240.0f, true) == 400);
    CHECK(render_picture_width(4.0f / 3.0f, true) == 400);
    CHECK(render_picture_width(32.0f / 9.0f, true) == 856);
    CHECK(render_picture_width(6.0f, true) == 1024);
}

// Exact 3D resolution off (as the app comes): the whole multiples of the app before it, from the screen's lines (5:3
// at most), either way round: a 1080-line screen stays at 5x, not 4.5x.
static void whole_multiples_when_not_exact() {
    CHECK(render_scale_whole(1920, 1080, 100) == RenderScale::Whole(5));
    CHECK(render_scale_whole(1080, 1920, 100) == RenderScale::Whole(5));
    CHECK(render_scale_whole(1280, 720, 100) == RenderScale::Whole(3));
    CHECK(render_scale_whole(2560, 1440, 100) == RenderScale::Whole(6));
    CHECK(render_scale_whole(3840, 2160, 100) == RenderScale::Whole(9));
    CHECK(render_scale_whole(2400, 1080, 100) == RenderScale::Whole(5));  // (a stretched phone: one scale, 5x)
    CHECK(render_scale_whole(1024, 768, 100) == RenderScale::Whole(3));   // (4:3: 614 lines of 5:3 shown, 2.56x up)
    CHECK(render_scale_whole(1920, 1080, 75) == RenderScale::Whole(3));
    CHECK(render_scale_whole(1920, 1080, 50) == RenderScale::Whole(2));
    CHECK(render_scale_whole(1920, 1080, 0).IsOne());
    CHECK(render_scale_whole(0, 0, 100).IsOne());
    CHECK(render_scale_whole(7680, 4320, 100) == RenderScale::Whole(10));  // (the renderer's 10x at most)
    for (int h = 240; h <= 4320; h += 7)  // (always whole, the same on both axes)
        for (int p : {100, 75, 50, 33}) CHECK(render_scale_whole(h * 2, h, p).IsWhole());
}

int main() {
    a_1080_screen_is_drawn_at_4_5();
    a_stretched_phone_gets_each_axis_its_own();
    whole_screens_keep_their_multiple();
    every_screen_and_shape_fits();
    percents_at_1080();
    bounds_per_axis();
    picture_widths();
    whole_multiples_when_not_exact();
    std::printf("render_scale_fit_test: %d failure(s)\n", failures);
    return failures;
}
