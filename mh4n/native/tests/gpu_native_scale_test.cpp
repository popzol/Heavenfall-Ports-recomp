// Derived from Azahar src/video_core/pica/regs_framebuffer.h (the colour address, format and size, the output merger words),
// regs_rasterizer.h (the viewport, the scissor, the depth range, the cull mode, the output map), regs_pipeline.h (the vertex
// arrays, the draw triggers), regs_shader.h (the vertex shader's program and uniform setup registers), regs_lighting.h (the
// lighting disable word) and pica_types.h (the float24 layout of F24), at 5f3306d13cab40bbd5cf38f2cf3ae8b6e6eedca6
// (GPL-2.0-or-later, as the files say: "Licensed under GPLv2 or any later version"), the register words as
// gpu_sampling_test.cpp and gpu_tev_test.cpp write them. The display transfer's words are those gpu/gx/blitter.h reads.
// Copyright 2017-2025 Citra Emulator Project / Azahar Emulator Project (regs_framebuffer.h, regs_pipeline.h, regs_shader.h)
// Copyright 2017-2026 Citra Emulator Project / Azahar Emulator Project (regs_rasterizer.h)
// Copyright 2017 Citra Emulator Project (regs_lighting.h)
// Copyright 2015-2026 Citra Emulator Project / Azahar Emulator Project (pica_types.h)
// The vertex-program words place their fields where externals/nihstro/include/nihstro/shader_bytecode.h does (the BSD 3-clause
// licence of nihstro; its text is reproduced in gpu_sampling_test.cpp, which writes the same words).
//
// The internal resolution (`--scale`, mh4n/render_scale.h) through `--gpu native`: a NativeGpu on the machine's Vulkan device fed
// command lists, its render targets loaded from guest memory and written back to it. Guest memory stays the 1x truth whatever the
// scale, so what a scale may change is only what the PICA's own rasterizer would leave to coverage (a pixel an edge crosses); every
// other byte written back must be the 1x one:
//   a. a load from guest memory and the write-back after it agree on which host pixel stands for a PICA pixel (load: host pixel p
//      takes PICA pixel Guest(p); write-back: PICA pixel g takes host pixel Middle(g)), so the pixels a draw does not touch come
//      back bit-exact, whether the draw is cut by a scissor (Include, or Exclude in the fragment stage) or by a viewport at odd PICA
//      rows and columns;
//   b. a flat quad whose edges lie on the PICA's 8 x 8 tile edges (whole host pixels at every eighth) writes back exactly the 1x
//      bytes;
//   c. a flat quad with edges at odd PICA coordinates writes back the 1x bytes everywhere two pixels or more from its edges;
//   d. a display transfer of a render target gives the display a picture Host_y(400) across and Host_x(240) down (the target's
//      width is the screen's vertical), upright; and since that picture shows the target's image one host pixel for one, the
//      target loaded from memory shows each PICA pixel on exactly the host pixels the mapping gives it.
// The 1x bytes are the same renderer's at 1x, each case checking first, at 1x, that the draw covered the pixels it says it did (so
// a mistake in the case's own geometry shows there, not as a scale's failure).
//
// Run on whatever Vulkan device the machine has; a case that needs a device skips with a message without one (and fails under
// MH4N_REQUIRE_VULKAN=1).
#include <doctest/doctest.h>

#include <array>
#include <cstring>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "gpu/backend/shared/shared_images.h"
#include "gpu/native/native_gpu.h"
#include "gpu/native/scaled_screens.h"
#include "gpu_capture/capture_host.h"
#include "mh4n/gpu.h"
#include "mh4n/render_scale.h"
#include "support/vulkan_device.h"

using mh4n::RenderScale;
using mh4n::s32;
using mh4n::u32;
using mh4n::u64;
using mh4n::u8;
namespace native = mh4n::gpu::native;
namespace test = mh4n::test;

namespace {

// ---- the scales -----------------------------------------------------------------------------------------------------------------

// The scales each case checks besides 1x (every case's reference): 3x, 4.5x, 39/8 x 36/8 (a fraction per axis) and "6x4.5" (6x
// across a screen, its target's height, and 4.5x down it, its width).
const RenderScale kScales[] = {RenderScale::Whole(3), RenderScale::Eighths(36), RenderScale{{39}, {36}},
                               RenderScale::FromScreen({48}, {36})};

native::NativeOptions OptionsAt(RenderScale scale) {
    native::NativeOptions options;
    options.scale = scale;
    // N2-08's provider: every pipeline built on a miss, so that no draw is left out while a worker builds it (the caching
    // provider's default)
    options.options = mh4n::ParseOptions("capture-player", {"--pipeline-provider", "default"});
    REQUIRE_MESSAGE(options.options.ok(), options.options.error());
    return options;
}

// What ScaledScreens::ScreenScale says at that scale.
bool SameScale(RenderScale screen_scale, RenderScale scale) {
    return screen_scale == scale;
}

std::string Name(RenderScale s) {
    return "scale x " + mh4n::AxisScaleText(s.x) + " (" + std::to_string(s.x.n) + "/8), y " + mh4n::AxisScaleText(s.y) + " (" +
           std::to_string(s.y.n) + "/8)";
}

// ---- registers and memory -----------------------------------------------------------------------------------------------------

constexpr u32 kFcram = mh4n::gpu_capture::kFcramPaddr;
constexpr u32 kVram = mh4n::gpu_capture::kVramPaddr;
constexpr u32 kListAddress = kFcram + 0x1000;
constexpr u32 kVertexBase = kFcram + 0x100000;  // each draw's vertices at their own address (kVertexStride apart)
constexpr u32 kVertexStride = 0x1000;
constexpr u32 kScreenOutput = kFcram + 0x400000;  // the display transfer's output
constexpr u32 kTargetBase = kVram + 0x10000;      // the targets of a case, kTargetStride apart
constexpr u32 kTargetStride = 0x10000;
constexpr u32 kScreenTarget = kVram + 0x100000;
// The wide render's top screen (mh4n/port hooks): a 240 x 512 target transferred from its row 88, 424 rows.
constexpr u32 kWideTarget = kVram + 0x200000, kWideOutput = kFcram + 0x500000;
constexpr u32 kWideHeight = 512, kWideFirstRow = 88, kWideRows = 424;
constexpr u32 kVramVaddr = 0x1F000000;  // VRAM's virtual address (FCRAM's physical addresses pass through as they are)

constexpr u32 kRegCull = 0x40, kRegViewportSizeX = 0x41, kRegViewportSizeY = 0x43, kRegDepthScale = 0x4D, kRegDepthOffset = 0x4E;
constexpr u32 kRegOutTotal = 0x4F, kRegOutMap = 0x50;
constexpr u32 kRegScissorMode = 0x65, kRegScissorXY1 = 0x66, kRegScissorXY2 = 0x67, kRegViewportCorner = 0x68, kRegDepthmap = 0x6D;
constexpr u32 kRegTextureMain = 0x80;
constexpr u32 kRegFragmentOperation = 0x100, kRegLogicOp = 0x102, kRegAlphaTest = 0x104, kRegDepthColorMask = 0x107;
constexpr u32 kRegAllowColor = 0x113, kRegAllowDepth = 0x115;
constexpr u32 kRegDepthFormat = 0x116, kRegColorFormat = 0x117, kRegDepthAddress = 0x11C, kRegColorAddress = 0x11D, kRegFbSize = 0x11E;
constexpr u32 kRegLightingDisable = 0x1C6;
constexpr u32 kRegUseGs = 0x229, kRegTopology = 0x25E;
constexpr u32 kVs = 0x2B0;

// Azahar's ScissorMode values.
constexpr u32 kScissorOff = 0, kScissorExclude = 1, kScissorInclude = 3;

// TEV stage 0 replaces with the primary colour (source 0) in both combiners; the other stages pass the previous one (source 15).
constexpr u32 kPrimarySources = 0x0u | (0xFu << 4) | (0xFu << 8) | (0x0u << 16) | (0xFu << 20) | (0xFu << 24);
constexpr u32 kPassSources = 0xFu | (0xFu << 4) | (0xFu << 8) | (0xFu << 16) | (0xFu << 20) | (0xFu << 24);

u32 F24(float f) {
    if (f == 0.0f) return 0;
    u32 bits;
    std::memcpy(&bits, &f, 4);
    const u32 sign = bits >> 31;
    const int exponent = static_cast<int>((bits >> 23) & 0xFF) - 127 + 63;
    return (sign << 23) | (static_cast<u32>(exponent) << 16) | ((bits >> 7) & 0xFFFF);
}

namespace pi {
// nihstro's field positions: opcode 26-31, destination 21-25, source 1 12-18, source 2 7-11, operand descriptor 0-6.
constexpr u32 MOV = 0x13, END = 0x22;
constexpr u32 V(u32 n) { return n; }
constexpr u32 O(u32 n) { return n; }
constexpr u32 Ins(u32 op, u32 dest, u32 s1, u32 s2) { return (op << 26) | (dest << 21) | (s1 << 12) | (s2 << 7); }
constexpr u32 kEnd = END << 26;
constexpr u32 IdentityDescriptor() {
    u32 w = 0xF;
    for (u32 c = 0; c < 4; ++c) {
        w |= c << (11 - 2 * c);
        w |= c << (20 - 2 * c);
        w |= c << (29 - 2 * c);
    }
    return w;
}
}  // namespace pi

// A command list as the command processor reads it: [value, header] pairs (a header is the register id and the four-byte mask).
class CmdList {
public:
    CmdList& Write(u32 id, u32 value) {
        words_.push_back(value);
        words_.push_back(id | (0xFu << 16));
        return *this;
    }
    CmdList& Program(u32 base, const std::vector<u32>& code, const std::vector<u32>& descs) {
        Write(base + 0x1B, 0);
        for (u32 w : code) Write(base + 0x1C, w);
        Write(base + 0x25, 0);
        for (u32 w : descs) Write(base + 0x26, w);
        return *this;
    }
    std::vector<u8> Bytes() const {
        std::vector<u8> bytes(words_.size() * 4);
        std::memcpy(bytes.data(), words_.data(), bytes.size());
        return bytes;
    }

private:
    std::vector<u32> words_;
};

// ---- targets, boxes and draws ---------------------------------------------------------------------------------------------------

// A colour buffer in guest memory: `format` is the PICA's (0 RGBA8, 3 RGB565).
struct Target {
    u32 address;
    u32 width, height;
    u32 format = 0;
    u32 Bpp() const { return format == 0 ? 4 : format == 1 ? 3 : 2; }
    u32 Bytes() const { return width * height * Bpp(); }
};

// A box of PICA pixels [x0, x1) x [y0, y1) in the target's window coordinates (the viewport's and the scissor's: y up, so that
// row y is guest row height - 1 - y).
struct Box {
    s32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool Empty() const { return x1 <= x0 || y1 <= y0; }
    bool Contains(s32 x, s32 y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
    // Within `margin` pixels of one of its edges (inside or outside): where coverage may differ between scales.
    bool NearEdge(s32 x, s32 y, s32 margin) const {
        const auto near = [&](s32 v, s32 edge) { return v >= edge - margin && v < edge + margin; };
        return near(x, x0) || near(x, x1) || near(y, y0) || near(y, y1);
    }
};

using Colour = std::array<u8, 4>;  // r, g, b, a

struct DrawDesc {
    Target target;
    Colour colour{};
    Box viewport;  // empty: the whole target
    u32 scissor_mode = kScissorOff;
    Box scissor;
    Box quad;  // empty: one triangle over the whole viewport (clipped to it)
};

// The guest bytes of a pixel of `colour` in the target's format: RGBA8 A, B, G, R; RGB565 a little-endian word, red in the high
// bits, each component cut from the top of its 8 bits.
std::vector<u8> PixelBytes(u32 format, const Colour& c) {
    if (format == 0) return {c[3], c[2], c[1], c[0]};
    const u32 word = u32(c[0] >> 3) << 11 | u32(c[1] >> 2) << 5 | u32(c[2] >> 3);
    return {static_cast<u8>(word), static_cast<u8>(word >> 8)};
}

// The byte offset of window pixel (x, y) in the target's tiled memory: guest row height - 1 - y, 8x8 tiles in Morton order
// (Azahar's MORTON_ROW / MORTON_X, as gpu_backend_readback_test pins them).
size_t Offset(const Target& t, u32 x, u32 y) {
    static const u32 kRow[8] = {0x00, 0x02, 0x08, 0x0A, 0x20, 0x22, 0x28, 0x2A};
    static const u32 kX[8] = {0x00, 0x01, 0x04, 0x05, 0x10, 0x11, 0x14, 0x15};
    const u32 gy = t.height - 1 - y;
    const size_t tile = size_t(gy / 8) * (t.width / 8) + x / 8;
    return (tile * 64 + kRow[gy % 8] + kX[x % 8]) * t.Bpp();
}

bool Same(const Target& t, const std::vector<u8>& a, const std::vector<u8>& b, u32 x, u32 y) {
    const size_t at = Offset(t, x, y);
    return std::memcmp(a.data() + at, b.data() + at, t.Bpp()) == 0;
}

std::vector<u8> RandomBytes(u32 size, u32 seed) {
    std::mt19937 rng(seed);
    std::vector<u8> bytes(size);
    for (u8& b : bytes) b = static_cast<u8>(rng() >> 24);
    return bytes;
}

std::vector<u8> FloatBytes(const std::vector<std::array<float, 4>>& vectors) {
    std::vector<u8> bytes(vectors.size() * 16);
    std::memcpy(bytes.data(), vectors.data(), bytes.size());
    return bytes;
}


struct Sim {
    mh4n::gpu_capture::CaptureHost host;
    std::unique_ptr<native::NativeGpu> gpu;
    u32 draws = 0;

    explicit Sim(RenderScale scale) : gpu(native::MakeNativeGpu(host, OptionsAt(scale))) {}

    void Write(u32 paddr, const std::vector<u8>& bytes) {
        REQUIRE(host.WriteBoth(paddr, bytes.data(), static_cast<u32>(bytes.size())));
    }
    std::vector<u8> Memory(u32 paddr, u32 size) {
        const u8* memory = host.PhysicalPointer(paddr, size);
        REQUIRE(memory != nullptr);
        return std::vector<u8>(memory, memory + size);
    }
    void Submit(const CmdList& list) {
        const std::vector<u8> bytes = list.Bytes();
        Write(kListAddress, bytes);
        mh4n::gpu::GxCommand command{};
        command.words[0] = 1;  // SubmitCmdList
        command.words[1] = kListAddress;
        command.words[2] = static_cast<u32>(bytes.size());
        gpu->Execute(command);
    }

    void Draw(const DrawDesc& d) {
        const Target& t = d.target;
        const Box vp = d.viewport.Empty() ? Box{0, 0, static_cast<s32>(t.width), static_cast<s32>(t.height)} : d.viewport;
        CmdList l;
        l.Write(kRegColorAddress, t.address >> 3);
        l.Write(kRegColorFormat, t.format << 16);
        l.Write(kRegDepthFormat, 0);
        l.Write(kRegDepthAddress, 0);  // no depth buffer
        l.Write(kRegFbSize, t.width | ((t.height - 1) << 12) | (1u << 24));  // width, height - 1, not flipped
        l.Write(kRegAllowColor, 0xF);
        l.Write(kRegAllowDepth, 0);
        l.Write(kRegFragmentOperation, 0);   // default fragment operation, no blending
        l.Write(kRegLogicOp, 3);             // Copy
        l.Write(kRegDepthColorMask, 0xF00);  // colour writes, no depth test
        l.Write(kRegAlphaTest, 0);
        l.Write(kRegLightingDisable, 1);
        l.Write(kRegViewportSizeX, F24(static_cast<float>(vp.x1 - vp.x0) / 2.0f));
        l.Write(kRegViewportSizeY, F24(static_cast<float>(vp.y1 - vp.y0) / 2.0f));
        l.Write(kRegViewportCorner, (static_cast<u32>(vp.x0) & 0x3FF) | ((static_cast<u32>(vp.y0) & 0x3FF) << 16));
        l.Write(kRegDepthScale, F24(-1.0f));
        l.Write(kRegDepthOffset, 0);
        l.Write(kRegDepthmap, 1);
        l.Write(kRegScissorMode, d.scissor_mode);
        if (d.scissor_mode != kScissorOff) {  // x1, y1 in the first word, the inclusive x2, y2 in the second
            l.Write(kRegScissorXY1, static_cast<u32>(d.scissor.x0) | (static_cast<u32>(d.scissor.y0) << 16));
            l.Write(kRegScissorXY2, static_cast<u32>(d.scissor.x1 - 1) | (static_cast<u32>(d.scissor.y1 - 1) << 16));
        }
        l.Write(kRegCull, 0);
        l.Write(kRegTextureMain, 0);  // no texture unit
        for (u32 base : {0xC0u, 0xC8u, 0xD0u, 0xD8u, 0xF0u, 0xF8u}) {
            l.Write(base + 0, base == 0xC0 ? kPrimarySources : kPassSources);
            l.Write(base + 1, 0);  // the source's own colour and alpha
            l.Write(base + 2, 0);  // Replace
        }
        // o0 = v0 (position), o1 = v1 (colour)
        using namespace pi;
        l.Program(kVs, {Ins(MOV, O(0), V(0), 0), Ins(MOV, O(1), V(1), 0), kEnd}, {IdentityDescriptor()});
        l.Write(kVs + 0x09, 1);  // two input attributes
        l.Write(kVs + 0x0A, 0);
        l.Write(kVs + 0x0B, 0x76543210u);
        l.Write(kVs + 0x0C, 0xFEDCBA98u);
        l.Write(kVs + 0x0D, 0x3);  // outputs o0 and o1
        l.Write(kRegOutTotal, 2);
        l.Write(kRegOutMap + 0, 0u | (1u << 8) | (2u << 16) | (3u << 24));    // the position
        l.Write(kRegOutMap + 1, 8u | (9u << 8) | (10u << 16) | (11u << 24));  // the colour
        l.Write(0x24A, 1);
        l.Write(0x251, 1);
        l.Write(kRegUseGs, 0);
        l.Write(kRegTopology, 0);  // triangle list
        // the vertices: (position, colour) float4 pairs in one loader
        const std::array<float, 4> c = {d.colour[0] / 255.0f, d.colour[1] / 255.0f, d.colour[2] / 255.0f, d.colour[3] / 255.0f};
        std::vector<std::array<float, 4>> v;
        if (d.quad.Empty()) {
            v = {{-1, -1, -0.5f, 1}, c, {3, -1, -0.5f, 1}, c, {-1, 3, -0.5f, 1}, c};
        } else {
            // the quad's corners in the viewport's clip space: x = -1 at its left edge, +1 at its right (y likewise)
            const auto nx = [&](s32 x) { return 2.0f * static_cast<float>(x - vp.x0) / static_cast<float>(vp.x1 - vp.x0) - 1.0f; };
            const auto ny = [&](s32 y) { return 2.0f * static_cast<float>(y - vp.y0) / static_cast<float>(vp.y1 - vp.y0) - 1.0f; };
            const float x0 = nx(d.quad.x0), x1 = nx(d.quad.x1), y0 = ny(d.quad.y0), y1 = ny(d.quad.y1);
            v = {{x0, y0, -0.5f, 1}, c, {x1, y0, -0.5f, 1}, c, {x1, y1, -0.5f, 1}, c,
                 {x0, y0, -0.5f, 1}, c, {x1, y1, -0.5f, 1}, c, {x0, y1, -0.5f, 1}, c};
        }
        const u32 vertices = kVertexBase + kVertexStride * draws++;
        Write(vertices, FloatBytes(v));
        l.Write(0x200, (vertices >> 4) << 1);
        l.Write(0x201, 0xFFu);
        l.Write(0x202, 1u << 28);
        l.Write(0x203, 0);
        l.Write(0x204, 0x10u);
        l.Write(0x205, (32u << 16) | (2u << 28));
        l.Write(0x228, static_cast<u32>(v.size() / 2)).Write(0x22A, 0).Write(0x22E, 0);  // DrawArrays
        Submit(l);
    }
};

// Whether the machine has a Vulkan device, asked once (making a device costs about a second on some drivers): the first case that
// asks skips (or fails) through RequireBackend, every later one through SkipOrFail.
bool HaveDevice() {
    static int known = -1;
    if (known < 0) {
        known = test::RequireBackend() != nullptr ? 1 : 0;
        return known == 1;
    }
    if (known == 0) test::SkipOrFail("no usable Vulkan device (found by an earlier case)");
    return known == 1;
}

// ---- the scene: every case's draws, at one scale, in one NativeGpu --------------------------------------------------------------

// Case a: the draw cut by a scissor (Include, or Exclude: everything but the box) or by a viewport; each into a target of each
// format, filled with its own random bytes.
struct Variant {
    const char* name;
    u32 scissor_mode;
    Box box;  // the scissor's, or the viewport's
};
const Variant kVariants[] = {{"scissor Include", kScissorInclude, Box{7, 13, 29, 35}},
                             {"scissor Exclude", kScissorExclude, Box{7, 13, 29, 35}},
                             {"viewport", kScissorOff, Box{5, 11, 27, 37}}};  // odd PICA columns and rows on every edge
const u32 kFormats[] = {0, 3};                                               // RGBA8, RGB565
// The pixels of a variant's draw (the others it leaves alone).
bool Covered(const Variant& v, u32 x, u32 y) {
    const bool in = v.box.Contains(static_cast<s32>(x), static_cast<s32>(y));
    return v.scissor_mode == kScissorExclude ? !in : in;
}

// Case d: a 240 x 400 target (the top screen's framebuffer: its width is the screen's vertical) whose memory holds a pattern
// that names each PICA pixel, its first 120 columns drawn over in one colour (the draw covers every row, so the whole target is
// loaded from memory), displayed through a display transfer.
const Colour kScreenDrawn = {0xE0, 0x20, 0x40, 0xFF};
constexpr u32 kScreenWidth = 240, kScreenHeight = 400, kScreenDrawnColumns = 120;
// PICA pixel (x, y) of the screen target: red x, green the low 8 bits of y, blue 0x80 and y's bit 8 (the drawn colour's blue has
// no 0x80).
Colour ScreenPattern(u32 x, u32 y) {
    return {static_cast<u8>(x), static_cast<u8>(y & 0xFF), static_cast<u8>(0x80 | (y >> 8)), 0xFF};
}
struct Named {
    bool pattern = false;  // the pixel is the pattern's (not the draw's, not anything else)
    u32 x = 0, y = 0;      // which PICA pixel it names
};
Named NameOf(const Colour& c) {
    if ((c[2] & 0xFE) != 0x80 || c[3] != 0xFF || c[0] >= kScreenWidth) return {};
    const u32 y = c[1] | (u32{c[2] & 1u} << 8);
    return y < kWideHeight ? Named{true, c[0], y} : Named{};  // (the wide target's rows too)
}

struct Planned {
    DrawDesc draw;
    std::vector<u8> original;         // the target's memory before the draw
    const Variant* variant = nullptr;  // case a's
};
// Every draw of cases a (first), b and c, each into its own target.
const std::vector<Planned>& Plan() {
    static const std::vector<Planned> plan = [] {
        std::vector<Planned> p;
        const auto add = [&](DrawDesc d, const Variant* v) {
            d.target.address = kTargetBase + kTargetStride * static_cast<u32>(p.size());
            p.push_back(Planned{d, RandomBytes(d.target.Bytes(), 0x5CA1E + static_cast<u32>(p.size())), v});
        };
        for (const Variant& v : kVariants) {
            for (const u32 format : kFormats) {
                DrawDesc d;
                d.target = Target{0, 40, 48, format};
                d.colour = {0xE8, 0x34, 0x9C, 0xC0};
                if (v.scissor_mode == kScissorOff) {
                    d.viewport = v.box;
                } else {
                    d.scissor_mode = v.scissor_mode;
                    d.scissor = v.box;
                }
                add(d, &v);
            }
        }
        DrawDesc on_tiles;  // case b
        on_tiles.target = Target{0, 40, 48, 0};
        on_tiles.colour = {0x21, 0xC4, 0x7A, 0xFF};
        on_tiles.quad = Box{8, 16, 32, 40};
        add(on_tiles, nullptr);
        DrawDesc odd;  // case c
        odd.target = Target{0, 40, 48, 0};
        odd.colour = {0x9A, 0x0E, 0xF1, 0x80};
        odd.quad = Box{5, 7, 31, 37};
        add(odd, nullptr);
        return p;
    }();
    return plan;
}
constexpr size_t kCaseA = 0, kCaseACount = 6, kCaseB = 6, kCaseC = 7;

struct Scene {
    RenderScale scale;
    std::vector<std::vector<u8>> written;  // each planned target's memory after the write-back
    bool has_screens = false;
    bool screen_scale_matches = false;
    mh4n::gpu::ScaledScreens::ScreenRead screen_read = mh4n::gpu::ScaledScreens::ScreenRead::None;
    std::vector<u8> picture;  // RGBA8, upright, top row first
    mh4n::gpu::ScaledScreens::ScreenRead wide_read = mh4n::gpu::ScaledScreens::ScreenRead::None;
    std::vector<u8> wide_picture;  // the wide target's, kWideRows from its row kWideFirstRow
    u64 draws = 0, dropped = 0;  // the renderer's counters
};

// The scene at `s`, drawn the first time a case asks for it (one device for every case at that scale).
const Scene& SceneAt(RenderScale s) {
    static std::vector<std::unique_ptr<Scene>> scenes;
    for (const auto& scene : scenes) {
        if (scene->scale == s) return *scene;
    }
    auto scene = std::make_unique<Scene>();
    scene->scale = s;
    {
        Sim sim(s);
        for (const Planned& p : Plan()) sim.Write(p.draw.target.address, p.original);
        const Target screen{kScreenTarget, kScreenWidth, kScreenHeight, 0};
        std::vector<u8> fill(screen.Bytes());
        for (u32 y = 0; y < screen.height; ++y) {
            for (u32 x = 0; x < screen.width; ++x) {
                const std::vector<u8> p = PixelBytes(0, ScreenPattern(x, y));
                std::memcpy(fill.data() + Offset(screen, x, y), p.data(), p.size());
            }
        }
        sim.Write(screen.address, fill);
        for (const Planned& p : Plan()) sim.Draw(p.draw);
        DrawDesc d;
        d.target = screen;
        d.colour = kScreenDrawn;
        d.quad = Box{0, 0, static_cast<s32>(kScreenDrawnColumns), static_cast<s32>(kScreenHeight)};
        sim.Draw(d);
        // DisplayTransfer: input, output, input size, output size (width | height << 16), flags 0 (tiled to linear, RGBA8 to
        // RGBA8, no flip, no scaling)
        mh4n::gpu::GxCommand transfer{};
        transfer.words[0] = 3;
        transfer.words[1] = screen.address - kVram + kVramVaddr;  // (a GX command names VRAM by its virtual address)
        transfer.words[2] = kScreenOutput;
        transfer.words[3] = kScreenWidth | (kScreenHeight << 16);
        transfer.words[4] = kScreenWidth | (kScreenHeight << 16);
        transfer.words[5] = 0;
        sim.gpu->Execute(transfer);
        auto* screens = dynamic_cast<mh4n::gpu::ScaledScreens*>(sim.gpu.get());
        REQUIRE(screens != nullptr);
        scene->has_screens = screens->HasScreens();
        scene->screen_scale_matches = SameScale(screens->ScreenScale(), s);
        scene->screen_read = screens->ReadScaledScreen(kScreenOutput, 0, kScreenWidth * 4, kScreenHeight, scene->picture, true);
        {
            const Target wide{kWideTarget, kScreenWidth, kWideHeight, 0};
            std::vector<u8> pattern(wide.Bytes());
            for (u32 y = 0; y < wide.height; ++y) {
                for (u32 x = 0; x < wide.width; ++x) {
                    const std::vector<u8> px = PixelBytes(0, ScreenPattern(x, y));
                    std::memcpy(pattern.data() + Offset(wide, x, y), px.data(), px.size());
                }
            }
            sim.Write(wide.address, pattern);
            DrawDesc w;  // (a draw, so that the renderer holds the target)
            w.target = wide;
            w.colour = kScreenDrawn;
            w.quad = Box{0, 0, static_cast<s32>(kScreenDrawnColumns), static_cast<s32>(kWideHeight)};
            sim.Draw(w);
            mh4n::gpu::GxCommand t{};
            t.words[0] = 3;
            t.words[1] = wide.address + kWideFirstRow * kScreenWidth * 4 - kVram + kVramVaddr;
            t.words[2] = kWideOutput;
            t.words[3] = kScreenWidth | (kWideRows << 16);
            t.words[4] = kScreenWidth | (kWideRows << 16);
            t.words[5] = 0;
            sim.gpu->Execute(t);
            scene->wide_read = screens->ReadScaledScreen(kWideOutput, 0, kScreenWidth * 4, kWideRows, scene->wide_picture, true);
        }
        sim.gpu->WriteBackColorBuffers();
        for (const Planned& p : Plan()) scene->written.push_back(sim.Memory(p.draw.target.address, p.draw.target.Bytes()));
        for (const mh4n::gpu::Counter& c : sim.gpu->PeekCounters()) {
            if (c.name == "native_draws") scene->draws = c.value;
            if (c.name == "native_draws_dropped") scene->dropped = c.value;
        }
    }
    scenes.push_back(std::move(scene));
    return *scenes.back();
}

// The pixels a check names, as text: the first few and how many.
struct Failures {
    int count = 0;
    std::string first;
    void Add(const std::string& what) {
        if (count++ < 3) first += (first.empty() ? "" : "; ") + what;
    }
    std::string Text() const { return std::to_string(count) + " pixels (" + first + ")"; }
};
std::string At(u32 x, u32 y) {
    return "(" + std::to_string(x) + ", " + std::to_string(y) + ")";
}
std::string Hex(const u8* bytes, u32 count) {
    static const char* const kDigits = "0123456789ABCDEF";
    std::string out;
    for (u32 i = 0; i < count; ++i) {
        out += kDigits[bytes[i] >> 4];
        out += kDigits[bytes[i] & 0xF];
    }
    return out;
}

// The case's own geometry, at 1x: every pixel the case says the draw covers has the draw's colour, every other pixel its original
// bytes. `covered(x, y)` says which.
template <typename F>
void CheckGeometryAt1x(const Planned& p, const std::vector<u8>& got, F covered) {
    const Target& t = p.draw.target;
    const std::vector<u8> drawn = PixelBytes(t.format, p.draw.colour);
    Failures wrong;
    for (u32 y = 0; y < t.height; ++y) {
        for (u32 x = 0; x < t.width; ++x) {
            const size_t at = Offset(t, x, y);
            const bool ok = covered(x, y) ? std::memcmp(got.data() + at, drawn.data(), t.Bpp()) == 0 : Same(t, got, p.original, x, y);
            if (!ok) wrong.Add(At(x, y) + (covered(x, y) ? " not drawn: " : " changed: ") + Hex(got.data() + at, t.Bpp()));
        }
    }
    CHECK_MESSAGE(wrong.count == 0, "at 1x the draw did not cover what the case says: " << wrong.Text());
}

}  // namespace

// ---- a. load, then write-back ------------------------------------------------------------------------------------------------------

// Catches a load (guest memory into the scaled image) and a write-back (the image into guest memory) that disagree on which host
// pixel stands for a PICA pixel: every pixel the draw leaves alone, in the rows of tiles the write-back writes, has gone through
// both and must come back bit-exact. And a scissor (the draw's rectangle for Include, the fragment stage's test for Exclude) or a
// viewport scaled with another mapping than the targets': the draw's own pixels are the 1x ones (all of them with a scissor, which
// cuts on whole PICA pixels; two pixels in from a viewport's edges).
TEST_CASE("native_scale/a_load_then_a_write_back_keep_every_pixel_the_draw_leaves_alone_bit_exact") {
    if (!HaveDevice()) return;
    const Scene& at1x = SceneAt(RenderScale::Whole(1));
    // every draw of the scene drawn (the planned ones and the two screen targets')
    CHECK(at1x.draws == Plan().size() + 2);
    CHECK(at1x.dropped == 0);
    for (size_t i = kCaseA; i < kCaseA + kCaseACount; ++i) {
        const Planned& p = Plan()[i];
        INFO(std::string(p.variant->name) << ", format " << p.draw.target.format << ", 1x");
        CheckGeometryAt1x(p, at1x.written[i], [&](u32 x, u32 y) { return Covered(*p.variant, x, y); });
    }
    for (const RenderScale s : kScales) {
        const Scene& scene = SceneAt(s);
        CHECK_MESSAGE(scene.draws == Plan().size() + 2, Name(s));
        CHECK_MESSAGE(scene.dropped == 0, Name(s));
        for (size_t i = kCaseA; i < kCaseA + kCaseACount; ++i) {
            const Planned& p = Plan()[i];
            const Variant& v = *p.variant;
            const Target& t = p.draw.target;
            INFO(std::string(v.name) << ", format " << t.format << ", " << Name(s));
            Failures changed, drawn;
            for (u32 y = 0; y < t.height; ++y) {
                for (u32 x = 0; x < t.width; ++x) {
                    if (!Covered(v, x, y)) {
                        if (!Same(t, scene.written[i], p.original, x, y)) changed.Add(At(x, y));
                    } else if (v.scissor_mode != kScissorOff || !v.box.NearEdge(static_cast<s32>(x), static_cast<s32>(y), 2)) {
                        if (!Same(t, scene.written[i], at1x.written[i], x, y)) drawn.Add(At(x, y));
                    }
                }
            }
            CHECK_MESSAGE(changed.count == 0, "pixels the draw leaves alone came back changed: " << changed.Text());
            CHECK_MESSAGE(drawn.count == 0, "pixels of the draw differ from 1x: " << drawn.Text());
        }
    }
}

// ---- b. a quad on tile edges -------------------------------------------------------------------------------------------------------

// Catches a draw whose edges at the PICA's tile edges do not land on the host pixels the load and the write-back use for them (the
// viewport scaled by g * N or rounded at a fraction, x and y swapped, one axis's scale for both): the whole buffer written back
// must be byte for byte the 1x one.
TEST_CASE("native_scale/a_flat_quad_on_tile_edges_writes_back_exactly_the_1x_bytes") {
    if (!HaveDevice()) return;
    const Planned& p = Plan()[kCaseB];
    const Target& t = p.draw.target;
    const Scene& at1x = SceneAt(RenderScale::Whole(1));
    CheckGeometryAt1x(p, at1x.written[kCaseB],
                      [&](u32 x, u32 y) { return p.draw.quad.Contains(static_cast<s32>(x), static_cast<s32>(y)); });
    for (const RenderScale s : kScales) {
        INFO(Name(s));
        const std::vector<u8>& got = SceneAt(s).written[kCaseB];
        Failures differ;
        for (u32 y = 0; y < t.height; ++y) {
            for (u32 x = 0; x < t.width; ++x) {
                if (!Same(t, got, at1x.written[kCaseB], x, y)) differ.Add(At(x, y));
            }
        }
        CHECK_MESSAGE(differ.count == 0, "differ from 1x: " << differ.Text());
    }
}

// ---- c. a quad at odd coordinates ------------------------------------------------------------------------------------------------

// Catches a draw placed with another mapping than the targets' when its edges fall inside host pixels (at 4.5x a PICA pixel is 4
// or 5 host pixels): away from the edges, where coverage cannot differ, the bytes written back are the 1x ones.
TEST_CASE("native_scale/a_flat_quad_at_odd_coordinates_writes_back_the_1x_bytes_two_pixels_from_its_edges") {
    if (!HaveDevice()) return;
    const Planned& p = Plan()[kCaseC];
    const Target& t = p.draw.target;
    const Scene& at1x = SceneAt(RenderScale::Whole(1));
    CheckGeometryAt1x(p, at1x.written[kCaseC],
                      [&](u32 x, u32 y) { return p.draw.quad.Contains(static_cast<s32>(x), static_cast<s32>(y)); });
    for (const RenderScale s : kScales) {
        INFO(Name(s));
        const std::vector<u8>& got = SceneAt(s).written[kCaseC];
        Failures differ;
        for (u32 y = 0; y < t.height; ++y) {
            for (u32 x = 0; x < t.width; ++x) {
                if (p.draw.quad.NearEdge(static_cast<s32>(x), static_cast<s32>(y), 2)) continue;
                if (!Same(t, got, at1x.written[kCaseC], x, y)) differ.Add(At(x, y));
            }
        }
        CHECK_MESSAGE(differ.count == 0, "differ from 1x away from the edges: " << differ.Text());
    }
}


// ---- d. the screen picture ---------------------------------------------------------------------------------------------------------

namespace {

// The screen picture of a scene: `across` x `down` RGBA8 pixels, top row first.
struct Picture {
    const std::vector<u8>& rgba;
    u32 across, down;
    Colour At(u32 x, u32 y) const {
        const u8* p = rgba.data() + (u64{y} * across + x) * 4;
        return Colour{p[0], p[1], p[2], p[3]};
    }
    bool RowIs(u32 y, const Colour& c) const {
        for (u32 x = 0; x < across; ++x) {
            if (At(x, y) != c) return false;
        }
        return true;
    }
};

// The picture of the scene at `s`, after the checks every picture case makes (nullopt: a check failed, the case stops).
std::optional<Picture> PictureAt(RenderScale s) {
    const Scene& scene = SceneAt(s);
    CHECK(scene.has_screens);
    CHECK(scene.screen_scale_matches);
    REQUIRE(scene.screen_read == mh4n::gpu::ScaledScreens::ScreenRead::Ready);
    const Picture picture{scene.picture, s.y.Host(kScreenHeight), s.x.Host(kScreenWidth)};
    const bool sized = scene.picture.size() == u64{picture.across} * picture.down * 4;
    CHECK_MESSAGE(sized, "the picture has " << scene.picture.size() / 4 << " pixels, not " << picture.across << " x " << picture.down);
    return sized ? std::optional<Picture>(picture) : std::nullopt;
}

}  // namespace

TEST_CASE("native_scale/shared_pictures_keep_their_own_submission_while_the_next_one_is_drawn") {
    using Screens = mh4n::gpu::ScaledScreens;
    {
        auto backend = test::RequireBackend();
        if (!backend) return;
        std::string why;
        if (!mh4n::gpu::rhi::SharedImages::Create(backend, &why)) {
            test::SkipCase("no shared images on this device: " + why);
            return;
        }
    }
    Sim sim(RenderScale::Whole(2));
    auto* screens = dynamic_cast<Screens*>(sim.gpu.get());
    REQUIRE(screens != nullptr);
    screens->SetSharedScreens(true);
    const Target screen{kScreenTarget, kScreenWidth, kScreenHeight, 0};
    sim.Write(screen.address, std::vector<u8>(screen.Bytes()));
    DrawDesc d;
    d.target = screen;
    d.colour = kScreenDrawn;
    d.quad = Box{0, 0, static_cast<s32>(kScreenDrawnColumns), static_cast<s32>(kScreenHeight)};
    // The touch screen always uses an upright copy. The top may use a direct target.
    for (u32 rows : {320u, kScreenHeight}) {
        Screens::SharedScreen pair[2];
        for (auto& frame : pair) {
            sim.Draw(d);
            mh4n::gpu::GxCommand transfer{};
            transfer.words[0] = 3;
            transfer.words[1] = screen.address - kVram + kVramVaddr;
            transfer.words[2] = kScreenOutput;
            transfer.words[3] = transfer.words[4] = kScreenWidth | (rows << 16);
            sim.gpu->Execute(transfer);
            REQUIRE(screens->ReadSharedScreen(kScreenOutput, 0, kScreenWidth * 4, rows, frame) == Screens::ScreenRead::Ready);
            REQUIRE(frame.picture != nullptr);
        }
        CHECK(pair[0].sequence < pair[1].sequence);
        CHECK(pair[0].picture->BufferId() != pair[1].picture->BufferId());
        for (const auto& frame : pair) {
            const auto& picture = *frame.picture;
            CHECK(picture.HardwareBuffer() != nullptr);
            if (rows == 320) CHECK(picture.Target() == nullptr);
            CHECK(picture.TransferSequence() == (picture.Target() ? 0 : frame.sequence));
            REQUIRE(picture.WaitReady(2'000'000'000ull));
            CHECK(picture.Ready());
            CHECK(picture.TakeSyncFd() == -1);
            if (const auto copy = picture.Reference()) {
                CHECK(copy->Target() == nullptr);
                CHECK(copy->TransferSequence() > 0);
                CHECK(copy->TransferSequence() <= frame.sequence);
                CHECK(copy->Ready());
            }
        }
    }
}

// Catches a screen picture sized with one axis's scale for both or by the scale instead of the mapping, or laid out with the axes
// swapped: the picture of the 240 x 400 target whose first 120 columns are drawn over is Host_y(400) pixels across and Host_x(240)
// down, and upright: one of the rows a quarter and three quarters down is the drawn colour all across, the other shows one PICA
// column of the target all across, and the middle column has Host_x(120) drawn pixels (give or take the display's one-pixel shift).
TEST_CASE("native_scale/a_display_transfer_gives_a_screen_picture_host_sized_on_each_axis_and_upright") {
    if (!HaveDevice()) return;
    for (const RenderScale s : kScales) {
        INFO(Name(s));
        const std::optional<Picture> picture = PictureAt(s);
        if (!picture) continue;
        const u32 quarter = picture->down / 4, three_quarters = picture->down * 3 / 4;
        const bool drawn_below = picture->RowIs(three_quarters, kScreenDrawn), drawn_above = picture->RowIs(quarter, kScreenDrawn);
        CHECK_MESSAGE(drawn_below != drawn_above, "the rows a quarter and three quarters down: drawn all across " << drawn_above << ", "
                                                                                                           << drawn_below);
        const u32 other = drawn_below ? quarter : three_quarters;
        const Named first = NameOf(picture->At(0, other));
        bool one_column = first.pattern;
        for (u32 x = 1; x < picture->across && one_column; ++x) {
            const Named n = NameOf(picture->At(x, other));
            one_column = n.pattern && n.x == first.x;
        }
        CHECK_MESSAGE(one_column, "the other row does not show one PICA column of the target all across");
        u32 drawn = 0;
        for (u32 y = 0; y < picture->down; ++y) drawn += picture->At(picture->across / 2, y) == kScreenDrawn;
        CHECK(drawn >= s.x.Host(kScreenDrawnColumns - 1));
        CHECK(drawn <= s.x.Host(kScreenDrawnColumns + 1));
    }
}

// Catches a load from guest memory that gives a host pixel another PICA pixel than Guest(p) (a nearest blit samples each host
// pixel's centre, which at 39/8 puts host pixel 4 in PICA pixel 0 where the mapping has PICA pixel 1 start), seen in the screen
// picture, which shows the scaled image one host pixel for one: across a row of the picture, picture column X shows the target's
// PICA row Guest_y(across - 1 - X) (the image's last host row first), every one of them; down the middle column, each PICA column
// of the target shows on exactly Size_x of its host pixels (the first and last runs are not counted: the display's one-pixel shift
// and the drawn columns cut them).
// Catches the wide render's top screen (a 512-row target transferred from its row 88, 424 rows: every hunt with the wide
// picture) taking another path or another place at a fraction: its picture is drawn by the renderer (not left to the slow
// path from memory), Host_y(424) across and Host_x(240) down, and below the display's shifted first run each host pixel
// shows the target's PICA pixel the shared mapping gives it (scaled_screens.h ScreenColumnOf, ScreenRowOf: the transfer's
// row, the framebuffer's column), the places the 1x picture enlarged takes too.
TEST_CASE("native_scale/the_wide_top_screen_from_row_88_is_drawn_on_the_gpu_with_each_pica_pixel_in_its_place") {
    if (!HaveDevice()) return;
    for (const RenderScale s : kScales) {
        INFO(Name(s));
        const Scene& scene = SceneAt(s);
        REQUIRE(scene.wide_read == mh4n::gpu::ScaledScreens::ScreenRead::Ready);
        const Picture picture{scene.wide_picture, s.y.Host(kWideRows), s.x.Host(kScreenWidth)};
        REQUIRE(scene.wide_picture.size() == u64{picture.across} * picture.down * 4);
        Failures wrong;
        for (u32 q = s.x.Host(1); q < picture.down; ++q) {
            const u32 column = kScreenWidth - mh4n::gpu::ScreenRowOf(s.x, kScreenWidth, q);  // (row 0's run is the shifted one)
            for (u32 x = 0; x < picture.across; ++x) {
                const Colour c = picture.At(x, q);
                if (c == kScreenDrawn) continue;  // (the drawn columns)
                const Named n = NameOf(c);
                // (the target is stored bottom up: memory from its row 88 on holds the pattern's rows 423 down to 0)
                const u32 row = kWideRows - 1 - mh4n::gpu::ScreenColumnOf(s.y, kWideRows, x);
                if (!n.pattern || n.x != column || n.y != row) {
                    wrong.Add(At(x, q) + " shows " + (n.pattern ? At(n.x, n.y) : "colour " + Hex(c.data(), 4)) + ", not " + At(column, row));
                }
            }
        }
        CHECK_MESSAGE(wrong.count == 0, wrong.Text());
    }
}

TEST_CASE("native_scale/a_target_loaded_from_memory_shows_each_pica_pixel_on_the_host_pixels_the_mapping_gives_it") {
    if (!HaveDevice()) return;
    for (const RenderScale s : kScales) {
        INFO(Name(s));
        const std::optional<Picture> picture = PictureAt(s);
        if (!picture) continue;
        const u32 quarter = picture->down / 4, three_quarters = picture->down * 3 / 4;
        const u32 row = NameOf(picture->At(0, quarter)).pattern ? quarter : three_quarters;
        Failures rows;
        for (u32 x = 0; x < picture->across; ++x) {
            const Named n = NameOf(picture->At(x, row));
            const u32 want = s.y.Guest(picture->across - 1 - x);
            if (!n.pattern || n.y != want) {
                rows.Add("column " + std::to_string(x) + " shows " + (n.pattern ? "row " + std::to_string(n.y) : std::string("no row")) +
                         ", not row " + std::to_string(want));
            }
        }
        CHECK_MESSAGE(rows.count == 0, "across the picture's row " << row << ": " << rows.Text());
        // the runs of one PICA column down the middle column
        struct Run {
            u32 column, length;
        };
        std::vector<Run> runs;
        for (u32 y = 0; y < picture->down; ++y) {
            const Named n = NameOf(picture->At(picture->across / 2, y));
            if (!n.pattern) continue;
            if (!runs.empty() && runs.back().column == n.x) {
                ++runs.back().length;
            } else {
                runs.push_back({n.x, 1});
            }
        }
        REQUIRE(runs.size() >= 3);
        Failures columns;
        for (size_t i = 1; i + 1 < runs.size(); ++i) {
            const Run& r = runs[i];
            const bool next = runs[i - 1].column == r.column + 1 || runs[i - 1].column + 1 == r.column;
            const u32 want = s.x.Size(r.column, r.column + 1);
            if (!next || r.length != want) {
                columns.Add("PICA column " + std::to_string(r.column) + " on " + std::to_string(r.length) + " host pixels, not " +
                            std::to_string(want) + (next ? "" : " (not next to the one before)"));
            }
        }
        CHECK_MESSAGE(columns.count == 0, "down the middle column: " << columns.Text());
    }
}
