// Heavenfall (B248): no ping-pong for the top screen's target at 1x.
//
// A draw that samples its own target and writes every pixel of its box is drawn into the target's twin, which then
// becomes the target (ping-pong, PingPongBox). The top screen's target keeps its images in hardware buffers the app
// shows (gpu3, ScreenTarget), so there both images are such buffers, and the twin of each frame's first ping-pong is
// one the app has just let go of. MH4U draws two or three full-screen ping-pongs a frame (its colour filters). At 1x
// on a Galaxy A52s (Adreno 642L, Vulkan 1.1.128), on the save's choice, the picture shown turned for about a second
// into blocks of 16x4 image pixels, some the scene and some saturated garbage (the driver's compressed tiles of a
// 32-bit image), around the save boxes the game drew after them. The target's bookkeeping (hand-overs, spares,
// ping-pongs, snapshots) was the same in striped and clean runs; full barriers (MH4N_IMAGE_BARRIERS=full) did not
// help; the same draws as a copy into a twin that is sampled (no ping-pong) never striped, nor did 2x.
// So at 1x the top screen's target samples its twin as it does without ping-pong: the copy is the box's rows of a
// 1x image. MH4N_SCREEN_PINGPONG_1X=1: ping-pong there too, as before (a measurement aid).
#pragma once

#include <cstdlib>

#include "mh4n/render_scale.h"
#include "mh4n/types.h"

namespace mh4n::gpu::native::hf {

// Whether a target may ping-pong: `screen` a screen target (its images the app's hardware buffers), `scale` its
// internal scale (any scale but exactly 1x, a fraction or one axis included, is not 1x), `as_before`
// MH4N_SCREEN_PINGPONG_1X=1.
constexpr bool PingPongAllowed(bool screen, RenderScale scale, bool as_before) {
    return as_before || !screen || !scale.IsOne();
}

inline bool ScreenPingPong1xAsBefore() {
    static const bool on = [] {
        const char* v = std::getenv("MH4N_SCREEN_PINGPONG_1X");
        return v != nullptr && *v == '1';
    }();
    return on;
}

}  // namespace mh4n::gpu::native::hf
