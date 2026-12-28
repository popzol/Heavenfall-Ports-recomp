// Written for this package: nothing is copied from Azahar here.
//
// The screens at the internal resolution (`--scale`, mh4n/render_scale.h): what the native renderer offers the display
// GPU (`native-display`, display_mem.cpp), found with dynamic_cast<ScaledScreens*>. Header-only, so the display GPU
// needs no link to the renderer.
//
// HOW A SCREEN IS MADE AT A SCALE. Guest memory stays the 1x truth: every write-back of a target downscales it (each
// pixel the host pixel in the middle of its run, render_scale.h's Middle), every load from memory upscales it (each
// host pixel its PICA pixel, Guest), and the GX engine's fills, transfers and copies run on the CPU at 1x as before.
// So that the targets keep their scaled picture between draws:
//   - after a GX command only the colour targets it writes are loaded again, and only their rows of tiles it touches
//     (depth targets start again at 1.0 after any command, as at 1x); a flush of a range and another target drawn over
//     part of a target do the same (native_gpu.cpp, MarkStale), where 1x loads the whole target again;
//   - a texture that is exactly a colour target held here (address, size, format) samples the target's scaled image
//     (its feedback copy when the draw draws into it too): MH4U composes its picture with such draws
//     (`--target-textures`, on by default at every scale; off, the picture is the 1x one enlarged). Any other texture
//     (a part of a target, another format, a cube) is decoded from guest memory, at 1x.
// What changes is what the phone sees:
//   - a display transfer whose input is a render target the renderer holds (the transfer's input address, width and
//     format match a colour target that is not stale, its rows lie in the target, tiled to linear, no scaling; at a
//     fraction, its rows' host pixels as many as its output rows' from 0) draws, on the GPU, the picture that
//     framebuffer will show: upright, at the scale, from the target's scaled image, through the same mapping the 1x
//     path takes (the transfer's flip and crop, the display's rotation and its one-pixel shift, here the host pixels
//     of the framebuffer's first column) and the same colour depths (the target's format, the transfer's output
//     format), then copies it to a host buffer;
//   - at VBlank the display GPU asks for the framebuffer the shadow registers show; when the renderer has its picture
//     (no fill, CPU write, other transfer or draw has touched that framebuffer since, and the display's format, row
//     length and rows match what the transfer wrote) that picture is published, else the 1x one, enlarged (each host
//     pixel the 1x pixel the renderer's picture shows there: ScreenColumnOf, ScreenRowOf) so a screen keeps one size
//     and every pixel its place.
//
// ASYNCHRONOUS SCREENS (`--async-screens`, on by default with native-display, at every scale, 1x included). On the CPU
// path a display transfer waits for the GPU: the source target is written back (the whole frame's GPU work) before the
// engine blits it. A transfer that reads a target the GPU has drawn since its last write-back, tiled to linear and
// unscaled (MH4U's two screens every frame), instead goes to the GPU as above, with no wait, plus a 1x copy of the
// source rows it reads; the engine skips only the blit (the registers and the PPF interrupt are as always), and the
// framebuffer's memory is owed. It is written (Materialize: the copy read back, the engine's own blit over it) as soon
// as something is about to read it: the CPU (InvalidateRegion; a flush keeps the bytes the CPU wrote), a GX command,
// a texture or a render target loaded from it, the display's memory path (PrepareMemory), the capture checks
// (WriteBackColorBuffers); a command that writes all of it drops it. The display publishes the GPU's picture when its
// copy is done; while it is not, the screen's other framebuffer (the frame before) if its picture is done, else the last
// picture again, for a few VBlanks at most (a GPU that stays behind is then waited for, so the screen never freezes).
//
// SHARED SCREENS (SetSharedScreens, asked by the display GPU when every sink of it shows present::SharedPicture: the
// Android app). The screen's picture is drawn into memory the app's own graphics read (gpu/backend/shared: an
// AHardwareBuffer), a different buffer each time while the last ones are still held, and nothing is read back: the
// display publishes the picture itself as soon as its drawing is submitted, with a sync file to wait on. A framebuffer
// whose picture was drawn so has no CPU copy (ReadScaledScreen gives None for it). Where the device cannot share
// images the renderer goes on as before. The top screen's picture is not even drawn: it is the render target's own
// image, which the reader turns upright (present::SharedPicture::Target, native_gpu.cpp's screen targets;
// MH4N_TARGET_SCREENS=0: drawn upright as the touch screen's is).
#pragma once

#include <memory>
#include <utility>
#include <vector>

#include "mh4n/present.h"
#include "mh4n/render_scale.h"
#include "mh4n/types.h"

namespace mh4n::gpu {

// The 1x pixel a host pixel of a screen's upright picture shows: the renderer's picture (the target's host pixels turned,
// kScreenFragmentGlsl) and the 1x one enlarged (display_mem) alike, so a screen that goes from one to the other keeps
// every pixel where it was. Across, the framebuffer's rows come from the target's image, which is stored bottom up, so
// the runs are mirrored: host column x shows 1x column width - 1 - Guest(Host(width) - 1 - x). Down, the display's
// one-pixel shift puts the framebuffer's column 0 (Host(1) host pixels) on top and the rest after it from the last
// column: host row q shows 1x row height - Guest(Host(height) + Host(1) - 1 - q). At a whole scale N both are x / N.
inline u32 ScreenColumnOf(AxisScale across, u32 width, u32 x) {
    return width - 1 - across.Guest(across.Host(width) - 1 - x);
}
inline u32 ScreenRowOf(AxisScale down, u32 height, u32 q) {
    const u32 shift = down.Host(1);
    return q < shift ? 0 : height - down.Guest(down.Host(height) + shift - 1 - q);
}
// The host columns [first, second) of 1x column `x` in a picture `width` columns wide (ScreenColumnOf's run of it).
inline std::pair<u32, u32> ScreenColumnRun(AxisScale across, u32 width, u32 x) {
    return {across.Host(width) - across.Host(width - x), across.Host(width) - across.Host(width - x - 1)};
}

class ScaledScreens {
public:
    virtual ~ScaledScreens() = default;

    // The internal scale: `x` on a framebuffer's rows (a screen's vertical), `y` across them (its horizontal).
    virtual RenderScale ScreenScale() const = 0;
    // The renderer makes screens (a scale other than 1x, or asynchronous screens); false: there is nothing to ask for.
    virtual bool HasScreens() const = 0;

    // The resources used by one actual transfer. A queued upload or omitted draw can
    // improve on the next picture. Refused textures and budget fallbacks cannot.
    struct ScreenWork {
        u32 entry = 0;
        bool world = false;
        u32 hd_pending = 0;
        u64 skipped = 0;
        bool substituted = false;  // the shared picture came from an earlier transfer
    };
    virtual ScreenWork WorkFor(u64 /*transfer*/, const present::SharedPicture* /*picture*/) const { return {}; }

    enum class ScreenRead { None, Pending, Ready };
    // The upright picture of the framebuffer at physical address `paddr` in display format `format` (the framebuffer
    // registers' numbering), `stride` bytes per row of the framebuffer (one displayed column) and `rows` rows (the
    // displayed width at 1x): y.Host(rows) x x.Host(stride / bytes per pixel) RGBA8 pixels (ScreenScale's axes, the
    // sizes of the runs from 0), top row first, alpha 255.
    // Ready: `rgba` has it. Pending (only without `wait`): the GPU has not finished it yet. None: the renderer has no
    // picture of that framebuffer (read guest memory, after PrepareMemory). `rgba` changes only when Ready. `sequence`
    // (when not null) gets the picture's place in the order the transfers ran (it only grows).
    virtual ScreenRead ReadScaledScreen(u32 paddr, u32 format, u32 stride, u32 rows, std::vector<u8>& rgba, bool wait,
                                        u64* sequence = nullptr) = 0;
    // The `sequence` ReadScaledScreen would give for that framebuffer's picture, with nothing read (the display skips
    // a picture it has already published: B521); 0 when there is no picture it could read.
    virtual u64 ScaledScreenSequence(u32 paddr, u32 format, u32 stride, u32 rows) {
        (void)paddr, (void)format, (void)stride, (void)rows;
        return 0;
    }

    // Guest memory [paddr, paddr + size) is about to be read: a framebuffer still owed there is written first.
    virtual void PrepareMemory(u32 paddr, u32 size) = 0;

    // Shared screens (above): asked once, on the renderer's own thread; the renderer makes them from its next screen on
    // when the device can.
    virtual void SetSharedScreens(bool on) { (void)on; }

    // The touch screen's picture is shown (false: nothing shows it, present::ScreenSink::ScreenHidden). Hidden, the
    // renderer leaves out the draws of the touch screen's turn into the target its transfer reads. Any thread.
    virtual void SetTouchScreenShown(bool shown) { (void)shown; }
    // The framebuffer at physical address `paddr` was last written by a transfer of the touch screen's turn whose draws
    // were left out: it holds the top screen's picture (the target the two screens share), not the touch screen's. The
    // display builds no picture of it (1.0.2). On the renderer's own thread.
    virtual bool ScreenLeftOut(u32 paddr) const {
        (void)paddr;
        return false;
    }
    struct SharedScreen {
        std::shared_ptr<const present::SharedPicture> picture;
        present::ImageRegion region;  // the screen in the picture's buffer: ReadScaledScreen's size
        u64 sequence = 0;             // as ReadScaledScreen's
    };
    // As ReadScaledScreen, for a picture drawn as a shared screen: Ready with `out` filled (whether or not the GPU has
    // finished it: the reader waits on it), or None.
    virtual ScreenRead ReadSharedScreen(u32 paddr, u32 format, u32 stride, u32 rows, SharedScreen& out) {
        (void)paddr, (void)format, (void)stride, (void)rows, (void)out;
        return ScreenRead::None;
    }
};

}  // namespace mh4n::gpu
