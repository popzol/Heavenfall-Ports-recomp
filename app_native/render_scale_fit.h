// The 3D resolution's arithmetic (app_settings.h render_scale_times): from the size the top screen's picture is shown at
// to the renderer's internal scale (mh4n/render_scale.h: each axis in eighths of the 3DS's pixels), and its label.
// Pure functions, so that the app's host tests check them (tests/render_scale_fit_test.cpp).
//
// Exact 3D resolution on ([Graphics] RenderScaleFit; off as the app comes, render_scale_whole's whole multiples then):
// the picture is `picture_w` x 240 of the game's pixels: wide_render's width (the shape's, in whole 8-pixel tiles), or
// the console's 400 stretched to the shape. Each axis gets the eighths that make it as many pixels as it is shown with:
// at 100 % at least that many (an eighth up, but within 1 % of the shown size: wide_render's width is whole 8-pixel
// tiles, a few pixels off the screen's shape, and that picture keeps one scale on both axes, the window stretching it by
// less than 1 %), below it the nearest eighth; never below 1x or above 10x. A 1920x1080 screen: 4.5x (1080 lines; the
// whole multiples made it 5x, 1200); a 3840x2160 one 9x; a 2400x1080 phone with a 400-wide picture stretched to it: 6
// across, 4.5 down.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>

#include "mh4n/render_scale.h"

// wide_render's picture width at this shape (the hooks' WideRows: the shape's width in whole 8-pixel tiles, at most the
// PICA's 1024 rows), or the console's 400 (wide_render off, or a shape no wider than 5:3).
inline int render_picture_width(float aspect, bool wide_render) {
    if (!wide_render || !(aspect > 400.0f / 240.0f)) return 400;
    return std::min(static_cast<int>(std::lround(240.0f * aspect / 8.0f)) * 8, 1024);
}

// One axis: `pixels` of the game's shown over `shown` of the screen's, at `percent`.
inline mh4n::AxisScale render_axis_fit(double shown, double pixels, int percent) {
    if (percent <= 0 || !(shown > 0) || !(pixels > 0)) return {mh4n::kScaleEighthsMin};
    const double eighths = shown / pixels * 8.0 * percent / 100.0;
    const double want = percent >= 100 ? std::ceil(eighths * 0.99) : std::round(eighths);  // (1 % of slack)
    return {static_cast<mh4n::u32>(std::clamp(want, double{mh4n::kScaleEighthsMin}, double{mh4n::kScaleEighthsMax}))};
}

// The scale of a picture `picture_w` x 240 shown `shown_w` x `shown_h` at `percent` (0: the 3DS's own, 1x).
inline mh4n::RenderScale render_scale_fit(double shown_w, double shown_h, int picture_w, int percent) {
    return mh4n::RenderScale::FromScreen(render_axis_fit(shown_w, picture_w, percent), render_axis_fit(shown_h, 240, percent));
}

// The whole multiples (Exact 3D resolution off, [Graphics] RenderScaleFit, as the app comes): the same times on both axes,
// from a `screen_w` x `screen_h` screen (either way round) whose top screen is taken as tall as it and, narrower than 5:3,
// as wide: at 100 % the multiple that is at least that many lines (720 lines: 3x; 1080: 5x; 1440: 6x), below it the
// nearest one, never below 1x or above 10x; `percent` 0 is the 3DS's (1x).
inline mh4n::RenderScale render_scale_whole(int screen_w, int screen_h, int percent) {
    const int w = std::max(screen_w, screen_h), h = std::min(screen_w, screen_h);
    if (percent <= 0 || w <= 0 || h <= 0) return mh4n::RenderScale::Whole(1);
    const double lines = std::min<double>(h, w * 3.0 / 5.0);
    const double times = lines / 240.0;
    const double want = percent >= 100 ? std::ceil(times * percent / 100.0 - 0.05) : std::round(times * percent / 100.0);
    return mh4n::RenderScale::Whole(static_cast<mh4n::u32>(std::clamp(want, 1.0, double{mh4n::kScaleEighthsMax / 8})));
}

// Each axis at least `floor` eighths and, when `limit` is above 0, at most `limit` (the Adreno fix's 3x, a GPU's largest
// image: first_run.h).
inline mh4n::RenderScale render_scale_bound(mh4n::RenderScale s, mh4n::u32 floor, mh4n::u32 limit) {
    auto bound = [&](mh4n::AxisScale a) {
        mh4n::u32 n = std::max(a.n, floor);
        if (limit > 0) n = std::min(n, std::max(limit, mh4n::kScaleEighthsMin));
        return mh4n::AxisScale{n};
    };
    return {bound(s.x), bound(s.y)};
}

// The label the settings show: "5x", "4.5x" ("4,5x" in Spanish), and across "×" down when they differ ("6×4.5x").
inline std::string render_scale_label(mh4n::RenderScale s, bool spanish) {
    std::string text = s.IsUniform() ? mh4n::AxisScaleText(s.x)
                                     : mh4n::AxisScaleText(s.Across()) + "\xC3\x97" + mh4n::AxisScaleText(s.Down());
    if (spanish) std::replace(text.begin(), text.end(), '.', ',');
    return text + "x";
}
