// The renderer's internal resolution (`--scale`): how many host pixels a PICA pixel becomes, on each axis of a render
// target, in eighths of a pixel (8 is 1x, 36 is 4.5x, 39 is 4.875x, 80 is 10x).
//
// A target is `width` x `height` PICA pixels in memory; its image on the GPU is Host(width) x Host(height) pixels, `x`
// on its width and `y` on its height. The 3DS's framebuffers are stored turned 90 degrees (present.h, Rotated90), so on
// a screen's target `x` is the screen's vertical (its 240 rows) and `y` its horizontal (its 400, or wider, columns):
// FromScreen takes them the way a screen is seen, across then down.
//
// The one mapping every part of the renderer uses (positions measured from the image's own origin, at 1x): PICA pixel
// g covers the host pixels [Host(g), Host(g + 1)), Host(g) = floor(g * n / 8); host pixel p lies in PICA pixel Guest(p);
// a run [g0, g1) is [Host(g0), Host(g1)), its size Size(g0, g1), never a size times the scale. So the pixels of a
// fraction are 4 or 5 wide at 4.5x, the same ones whichever pass loads, draws, copies or reads them back, and the edges of
// the PICA's 8 x 8 tiles always fall on whole host pixels (n eighths times 8). At a whole scale (n a multiple of 8) every
// value is exactly the old `g * N`.
#pragma once

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

#include "mh4n/types.h"

namespace mh4n {

// The largest scale on an axis (10x) and the smallest (1x), in eighths.
inline constexpr u32 kScaleEighthsMin = 8;
inline constexpr u32 kScaleEighthsMax = 80;

// One axis: `n` eighths, kScaleEighthsMin to kScaleEighthsMax.
struct AxisScale {
    u32 n = 8;

    // Where PICA pixel `g` starts in the image (and where the run before it ends).
    constexpr u32 Host(u32 g) const { return static_cast<u32>(u64{g} * n / 8); }
    // The PICA pixel host pixel `p` lies in.
    constexpr u32 Guest(u32 p) const { return static_cast<u32>((u64{p} * 8 + 7) / n); }
    // The first PICA pixel that starts at `p` or after it: the host run [p0, p1) lies in the PICA pixels
    // [Guest(p0), GuestEnd(p1)).
    constexpr u32 GuestEnd(u32 p) const { return static_cast<u32>((u64{p} * 8 + n - 1) / n); }
    // The host size of the PICA run [g0, g1).
    constexpr u32 Size(u32 g0, u32 g1) const { return Host(g1) - Host(g0); }
    // The host pixel a readback or a reduction takes for PICA pixel `g`: the middle of its run (g * N + N / 2 at N x).
    constexpr u32 Middle(u32 g) const { return (Host(g) + Host(g + 1)) / 2; }
    // The exact position of `g` (a viewport's corner may be anywhere: the geometry scales without a rounding).
    constexpr double Exact(double g) const { return g * n / 8.0; }
    // A whole number of times (the old integer scale), and which.
    constexpr bool IsWhole() const { return n % 8 == 0; }
    constexpr u32 Times() const { return n / 8; }  // (rounded down)
    constexpr double Value() const { return n / 8.0; }

    friend constexpr bool operator==(AxisScale a, AxisScale b) { return a.n == b.n; }
    friend constexpr bool operator!=(AxisScale a, AxisScale b) { return a.n != b.n; }
};

struct RenderScale {
    AxisScale x;  // a target's width (a screen's vertical)
    AxisScale y;  // a target's height (a screen's horizontal)

    static constexpr RenderScale Whole(u32 times) { return {{times * 8}, {times * 8}}; }
    static constexpr RenderScale Eighths(u32 n) { return {{n}, {n}}; }
    // A screen's scale as seen: `across` its horizontal, `down` its vertical.
    static constexpr RenderScale FromScreen(AxisScale across, AxisScale down) { return {down, across}; }
    constexpr AxisScale Across() const { return y; }
    constexpr AxisScale Down() const { return x; }

    // Exactly 1x: the PICA's own resolution, as without the option.
    constexpr bool IsOne() const { return x.n == 8 && y.n == 8; }
    constexpr bool IsUniform() const { return x == y; }
    // A whole number of times, the same on both axes (the only scales before the fractions).
    constexpr bool IsWhole() const { return IsUniform() && x.IsWhole(); }
    // Host pixels of a target of `width` x `height` PICA pixels.
    constexpr u64 Area(u32 width, u32 height) const { return u64{x.Host(width)} * y.Host(height); }
    // Both axes kept to kScaleEighthsMin..kScaleEighthsMax.
    constexpr RenderScale Clamped() const {
        return {{std::clamp(x.n, kScaleEighthsMin, kScaleEighthsMax)}, {std::clamp(y.n, kScaleEighthsMin, kScaleEighthsMax)}};
    }

    friend constexpr bool operator==(RenderScale a, RenderScale b) { return a.x == b.x && a.y == b.y; }
    friend constexpr bool operator!=(RenderScale a, RenderScale b) { return !(a == b); }
};

// An axis as text: "5", "4.5", "4.875" (an eighth has at most three decimals; a point whatever the C locale says).
inline std::string AxisScaleText(AxisScale a) {
    static constexpr const char* kEighths[8] = {"", ".125", ".25", ".375", ".5", ".625", ".75", ".875"};
    return std::to_string(a.n / 8) + kEighths[a.n % 8];
}

// A scale as `--scale` takes it and the logs show it: "4.5" when both axes agree, else across "x" down ("6x4.5", the
// way a screen's size is written).
inline std::string RenderScaleText(RenderScale s) {
    return s.IsUniform() ? AxisScaleText(s.x) : AxisScaleText(s.Across()) + "x" + AxisScaleText(s.Down());
}

// `--scale`'s value: "N", "4.5" (both axes), or "ACROSSxDOWN" ("6x4.5"; "," also separates them). Each is rounded to the
// nearest eighth. nullopt when it is not that, or an axis is outside 1 to 10 (the caller says so and keeps it in range).
inline std::optional<RenderScale> ParseRenderScale(std::string_view text) {
    // Digits, then a point and digits (no sign, no exponent; read without the C locale), in millionths.
    auto axis = [](std::string_view part) -> std::optional<AxisScale> {
        if (part.empty() || part.size() > 12) {
            return std::nullopt;
        }
        u64 whole = 0, fraction = 0, unit = 1000000;
        bool point = false, digits = false;
        for (const char c : part) {
            if (c == '.' && !point) {
                point = true;
            } else if (c >= '0' && c <= '9') {
                digits = true;
                if (!point) {
                    whole = whole * 10 + static_cast<u64>(c - '0');
                } else if (unit > 1) {
                    unit /= 10;
                    fraction += static_cast<u64>(c - '0') * unit;
                }
            } else {
                return std::nullopt;
            }
        }
        const u64 millionths = whole * 1000000 + fraction;
        const u64 eighths = (millionths * 8 + 500000) / 1000000;  // the nearest eighth
        if (!digits || eighths < kScaleEighthsMin || eighths > kScaleEighthsMax) {
            return std::nullopt;
        }
        return AxisScale{static_cast<u32>(eighths)};
    };
    const std::size_t cut = text.find_first_of("x,");
    if (cut == std::string_view::npos) {
        const std::optional<AxisScale> a = axis(text);
        return a ? std::optional<RenderScale>(RenderScale{*a, *a}) : std::nullopt;
    }
    const std::optional<AxisScale> across = axis(text.substr(0, cut));
    const std::optional<AxisScale> down = axis(text.substr(cut + 1));
    return across && down ? std::optional<RenderScale>(RenderScale::FromScreen(*across, *down)) : std::nullopt;
}

}  // namespace mh4n
