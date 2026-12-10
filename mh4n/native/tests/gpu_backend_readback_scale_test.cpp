// The backend's readback (ReadbackToGuest) from an image drawn at an internal scale (`--scale`, mh4n/render_scale.h). The rect is
// in the image's own 1x pixels; the image is the target at the scale, Host_x(width) x Host_y(height) host pixels (x on the image's
// width, y on its height). Every guest pixel takes ONE host pixel: the middle of its own run on each axis, (Middle_x(ix),
// Middle_y(iy)), where ix is the pixel's 1x image column and iy its 1x image row (guest row gy of the rect is image row
// rect.y + rect.height - 1 - gy, as gpu_backend_readback_test pins at 1x). At a whole scale N that is (ix * N + N / 2, iy * N + N / 2),
// exactly what the readback took before the fractions.
//
// The image holds a pattern in which every host pixel's value says where it is, so a readback that takes a wrong host pixel shows
// which one it took. The expected bytes come from render_scale.h's AxisScale (pinned by render_scale_test) and from the formats'
// bit layouts, written out by hand below as gpu_backend_readback_test writes them; none is computed with the code under test.
//
// Run on whatever Vulkan device the machine has; a case that needs a device skips with a message without one (and fails under
// MH4N_REQUIRE_VULKAN=1).
#include <doctest/doctest.h>

#include <cstring>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "gpu/backend/targets/upload.h"
#include "mh4n/render_scale.h"
#include "support/vulkan_device.h"

using mh4n::AxisScale;
using mh4n::RenderScale;
using mh4n::u16;
using mh4n::u32;
using mh4n::u64;
using mh4n::u8;
namespace test = mh4n::test;
using namespace mh4n::gpu::rhi;

namespace {

// ---- the scales ---------------------------------------------------------------------------------------------------------

// Whole scales (1x, the even and odd ones, the largest), and fractions: 4.5x (PICA pixels 4 or 5 host pixels wide), 39/8 x 36/8
// and the same swapped (one scale per axis: a mix-up of x and y shows), 9/8 (runs of 1 or 2 host pixels: the middle of a run of
// 2 is its second pixel).
const RenderScale kScales[] = {RenderScale::Whole(1),   RenderScale::Whole(2),     RenderScale::Whole(3),
                               RenderScale::Whole(5),   RenderScale::Eighths(80),  RenderScale::Eighths(36),
                               RenderScale{{39}, {36}}, RenderScale{{36}, {39}},   RenderScale::Eighths(9)};

std::string Name(RenderScale s) {
    return "scale x " + mh4n::AxisScaleText(s.x) + " (" + std::to_string(s.x.n) + "/8), y " + mh4n::AxisScaleText(s.y) + " (" +
           std::to_string(s.y.n) + "/8)";
}

// The target the cases read: 40 x 48 PICA pixels (5 x 6 tiles), and the rects read from it: the whole of it, one at odd tile
// offsets that is an odd number of tiles each way, and one tile at odd tile offsets.
constexpr u32 kWidth = 40, kHeight = 48;
const Rect kRects[] = {Rect{0, 0, kWidth, kHeight}, Rect{8, 24, 24, 24}, Rect{24, 8, 8, 8}};

// ---- helpers --------------------------------------------------------------------------------------------------------------

std::shared_ptr<Backend> MakeBackend(bool mask_d24s8 = false) {
    BackendOptions options;
    if (mask_d24s8) options.mask = options.mask.With(Cap::D24S8);
    return test::RequireBackend(options);
}

std::shared_ptr<Image> MakeImage(Backend& backend, Format format, u32 width, u32 height) {
    ImageDesc desc;
    desc.format = format;
    desc.width = width;
    desc.height = height;
    desc.name = "scaled readback test image";
    Result<std::shared_ptr<Image>> image = backend.CreateImage(desc);
    REQUIRE_MESSAGE(image.ok(), image.error());
    return *image;
}

// Fills one aspect of the whole image from host bytes (rows tightly packed, image row 0 first).
void Upload(Backend& backend, Image& image, u32 width, u32 height, ImageAspect aspect, const std::vector<u8>& bytes) {
    Recorder rec = backend.BeginRecording();
    BufferImageRegion region;
    region.image_rect = Rect{0, 0, width, height};
    region.aspect = aspect;
    Result<void> upload = UploadToImage(backend, rec, image, region, bytes);
    REQUIRE_MESSAGE(upload.ok(), upload.error());
    backend.WaitIdle(backend.Submit(std::move(rec)));
}

// The byte offset of guest pixel (gx, gy) in a tiled buffer `width` wide (Azahar's MORTON_ROW / MORTON_X, as in
// gpu_backend_readback_test, which pins this model by literal bytes).
size_t GuestOffset(u32 width, u32 gx, u32 gy, u32 bpp) {
    static const u32 kRow[8] = {0x00, 0x02, 0x08, 0x0A, 0x20, 0x22, 0x28, 0x2A};
    static const u32 kX[8] = {0x00, 0x01, 0x04, 0x05, 0x10, 0x11, 0x14, 0x15};
    const size_t tile = size_t(gy / 8) * (width / 8) + gx / 8;
    return (tile * 64 + kRow[gy % 8] + kX[gx % 8]) * bpp;
}

// The host pixel the readback must take for guest pixel (gx, gy) of `rect`.
struct HostPixel {
    u32 x, y;
};
HostPixel Expected(RenderScale s, const Rect& rect, u32 gx, u32 gy) {
    const u32 ix = static_cast<u32>(rect.x) + gx;
    const u32 iy = static_cast<u32>(rect.y) + rect.height - 1 - gy;
    return {s.x.Middle(ix), s.y.Middle(iy)};
}

// The guest bytes of `rect` read at scale `s`: `pixel(host)` gives the bytes of the host pixel the readback must take.
template <typename F>
std::vector<u8> ExpectedBytes(RenderScale s, const Rect& rect, u32 bpp, F pixel) {
    std::vector<u8> bytes(size_t(rect.width) * rect.height * bpp, 0xEE);
    for (u32 gy = 0; gy < rect.height; ++gy) {
        for (u32 gx = 0; gx < rect.width; ++gx) {
            const std::vector<u8> p = pixel(Expected(s, rect, gx, gy));
            if (p.size() != bpp) FAIL("a pixel of " << p.size() << " bytes, not " << bpp);
            std::memcpy(bytes.data() + GuestOffset(rect.width, gx, gy, bpp), p.data(), bpp);
        }
    }
    return bytes;
}

std::vector<u8> Readback(Backend& backend, const Image& image, const Rect& rect, PicaFormat format, u32 bpp, RenderScale s) {
    std::vector<u8> bytes(size_t(rect.width) * rect.height * bpp, 0xCC);
    Result<void> result = backend.ReadbackToGuest(image, rect, format, bytes, s);
    REQUIRE_MESSAGE(result.ok(), result.error());
    return bytes;
}

std::vector<u8> Le16(u32 word) {
    return {static_cast<u8>(word & 0xFF), static_cast<u8>((word >> 8) & 0xFF)};
}

// ---- the colour pattern ---------------------------------------------------------------------------------------------------

u8 Reverse8(u32 v) {
    u8 r = 0;
    for (u32 i = 0; i < 8; ++i) {
        if ((v >> i) & 1u) r = static_cast<u8>(r | (1u << (7 - i)));
    }
    return r;
}

// Host pixel (px, py) of the colour image: the low 8 bits of px, bit-reversed, in red, those of py in green, bits 8 to 11 of
// each in blue, and px + py in alpha. Reversed so that a format that keeps only a component's top bits (RGBA4 keeps 4, RGB565
// 5 or 6) still holds the LOW bits of the position: every format tells apart host pixels less than 16 apart on each axis.
struct Texel {
    u8 r, g, b, a;
};
Texel Pattern(u32 px, u32 py) {
    return {Reverse8(px & 0xFF), Reverse8(py & 0xFF), Reverse8(((px >> 8) & 0xF) | (((py >> 8) & 0xF) << 4)),
            Reverse8((px + py) & 0xFF)};
}
std::vector<u8> PatternImage(u32 width, u32 height) {
    std::vector<u8> bytes;
    bytes.reserve(size_t(width) * height * 4);
    for (u32 py = 0; py < height; ++py) {
        for (u32 px = 0; px < width; ++px) {
            const Texel t = Pattern(px, py);
            bytes.insert(bytes.end(), {t.r, t.g, t.b, t.a});
        }
    }
    return bytes;
}
// Which host pixel an RGBA8 guest pixel (bytes A, B, G, R) came from: for the failure message.
std::string WhereFrom(const u8* abgr) {
    const u32 hi = Reverse8(abgr[1]);
    const u32 px = Reverse8(abgr[3]) | ((hi & 0xF) << 8), py = Reverse8(abgr[2]) | ((hi >> 4) << 8);
    return "(" + std::to_string(px) + ", " + std::to_string(py) + ")";
}

// The PICA formats' bytes of a texel, by hand (gpu_backend_readback_test's header): RGBA8 A,B,G,R; RGB8 B,G,R; the 16-bit
// formats little-endian words with red in the high bits, each component cut from the top of the 8-bit one.
struct ColourFormat {
    PicaFormat pica;
    u32 bpp;
    const char* name;
};
const ColourFormat kColourFormats[] = {{PicaFormat::Rgba8, 4, "RGBA8"}, {PicaFormat::Rgb8, 3, "RGB8"},
                                       {PicaFormat::Rgb565, 2, "RGB565"}, {PicaFormat::Rgb5A1, 2, "RGB5A1"},
                                       {PicaFormat::Rgba4, 2, "RGBA4"}};
std::vector<u8> Encode(PicaFormat format, const Texel& t) {
    switch (format) {
    case PicaFormat::Rgba8: return {t.a, t.b, t.g, t.r};
    case PicaFormat::Rgb8: return {t.b, t.g, t.r};
    case PicaFormat::Rgb565: return Le16(u32(t.r >> 3) << 11 | u32(t.g >> 2) << 5 | u32(t.b >> 3));
    case PicaFormat::Rgb5A1: return Le16(u32(t.r >> 3) << 11 | u32(t.g >> 3) << 6 | u32(t.b >> 3) << 1 | u32(t.a >> 7));
    case PicaFormat::Rgba4: return Le16(u32(t.r >> 4) << 12 | u32(t.g >> 4) << 8 | u32(t.b >> 4) << 4 | u32(t.a >> 4));
    default: break;
    }
    FAIL("not a colour format");
    return {};
}

// The first guest pixel whose bytes differ, for the failure message.
std::string FirstDifference(const std::vector<u8>& got, const std::vector<u8>& want, RenderScale s, const Rect& rect, u32 bpp,
                            bool rgba8) {
    if (got.size() != want.size()) return "sizes differ";
    int differing = 0;
    std::string first;
    for (u32 gy = 0; gy < rect.height; ++gy) {
        for (u32 gx = 0; gx < rect.width; ++gx) {
            const size_t at = GuestOffset(rect.width, gx, gy, bpp);
            if (std::memcmp(got.data() + at, want.data() + at, bpp) == 0) continue;
            if (differing++ == 0) {
                const HostPixel h = Expected(s, rect, gx, gy);
                std::ostringstream out;
                out << "guest pixel (" << gx << ", " << gy << ") should be host pixel (" << h.x << ", " << h.y << ")";
                if (rgba8) out << " and is host pixel " << WhereFrom(got.data() + at);
                first = out.str();
            }
        }
    }
    return std::to_string(differing) + " guest pixels differ; the first: " + first;
}

// ---- the depth patterns ------------------------------------------------------------------------------------------------------

// D16: the low 8 bits of px and py (the readback rounds the 16-bit value back to the stored integer: exact).
u32 D16Pattern(u32 px, u32 py) {
    return (px & 0xFF) | ((py & 0xFF) << 8);
}
// D24: px in bits 14-23, py in bits 4-13 and 8 in the low 4 bits, so that a depth read back one off (a D24 attachment's float
// path may be: gpu_backend_readback_test, kQuarter) still has the position in its top 20 bits.
u32 D24Pattern(u32 px, u32 py) {
    return ((px & 0x3FF) << 14) | ((py & 0x3FF) << 4) | 0x8;
}
u8 StencilPattern(u32 px, u32 py) {
    return static_cast<u8>((px & 0xF) | ((py & 0xF) << 4));
}

}  // namespace

// ---- colour ------------------------------------------------------------------------------------------------------------------

// Catches: a readback that takes g * N (or any host pixel but the middle of the PICA pixel's run), the middle rounded another way,
// x and y swapped, one axis's scale used for both, the row flip done in host pixels instead of PICA pixels, a rect offset that is
// not converted with the mapping.
TEST_CASE("scaled_readback/every_colour_format_takes_the_middle_host_pixel_of_each_pica_pixel_on_each_axis") {
    std::shared_ptr<Backend> backend = MakeBackend();
    if (!backend) return;
    for (const RenderScale s : kScales) {
        const u32 width = s.x.Host(kWidth), height = s.y.Host(kHeight);
        std::shared_ptr<Image> image = MakeImage(*backend, Format::Rgba8Unorm, width, height);
        Upload(*backend, *image, width, height, ImageAspect::Color, PatternImage(width, height));
        for (const Rect& rect : kRects) {
            for (const ColourFormat& f : kColourFormats) {
                INFO(Name(s) << ", image " << width << " x " << height << ", rect (" << rect.x << ", " << rect.y << ") " << rect.width
                             << " x " << rect.height << ", " << f.name);
                const std::vector<u8> got = Readback(*backend, *image, rect, f.pica, f.bpp, s);
                const std::vector<u8> want =
                    ExpectedBytes(s, rect, f.bpp, [&](HostPixel h) { return Encode(f.pica, Pattern(h.x, h.y)); });
                CHECK_MESSAGE(got == want, FirstDifference(got, want, s, rect, f.bpp, f.pica == PicaFormat::Rgba8));
            }
        }
    }
}

// ---- depth and stencil ---------------------------------------------------------------------------------------------------------

// Catches the same mistakes in the depth passes (D16 from a D16 image; D24 and D24S8 from a D24S8 image, as the device stores it
// and with the d24s8 bit masked, the PC's D32S8 path), and a stencil plane read at another host pixel than the depth.
TEST_CASE("scaled_readback/depth_and_stencil_take_the_middle_host_pixel_of_each_pica_pixel_on_each_axis") {
    for (const bool masked : {false, true}) {
        std::shared_ptr<Backend> backend = MakeBackend(masked);
        if (!backend) return;
        for (const RenderScale s : kScales) {
            const u32 width = s.x.Host(kWidth), height = s.y.Host(kHeight);
            // D16
            {
                std::shared_ptr<Image> image = MakeImage(*backend, Format::D16Unorm, width, height);
                std::vector<u8> words;
                for (u32 py = 0; py < height; ++py) {
                    for (u32 px = 0; px < width; ++px) {
                        const std::vector<u8> w = Le16(D16Pattern(px, py));
                        words.insert(words.end(), w.begin(), w.end());
                    }
                }
                Upload(*backend, *image, width, height, ImageAspect::Depth, words);
                for (const Rect& rect : kRects) {
                    INFO("masked " << masked << ", " << Name(s) << ", rect (" << rect.x << ", " << rect.y << ") " << rect.width << " x "
                                   << rect.height << ", D16");
                    const std::vector<u8> got = Readback(*backend, *image, rect, PicaFormat::D16, 2, s);
                    const std::vector<u8> want = ExpectedBytes(s, rect, 2, [](HostPixel h) { return Le16(D16Pattern(h.x, h.y)); });
                    CHECK_MESSAGE(got == want, FirstDifference(got, want, s, rect, 2, false));
                }
            }
            // D24S8 (stored as D24S8, or D32S8 where the device has no D24S8 or the bit is masked)
            {
                std::shared_ptr<Image> image = MakeImage(*backend, Format::D24S8, width, height);
                const bool d32 = image->GetFormat() == Format::D32S8;
                REQUIRE((d32 || image->GetFormat() == Format::D24S8));
                if (masked) CHECK(d32);
                std::vector<u8> depth, stencil;
                for (u32 py = 0; py < height; ++py) {
                    for (u32 px = 0; px < width; ++px) {
                        const u32 d24 = D24Pattern(px, py);
                        u32 word = d24;  // D24S8's depth aspect: the 24-bit value in the low bits of a 32-bit word
                        if (d32) {
                            const float f = static_cast<float>(d24) / 16777215.0f;  // D32S8's: the float
                            std::memcpy(&word, &f, 4);
                        }
                        depth.insert(depth.end(), {static_cast<u8>(word), static_cast<u8>(word >> 8), static_cast<u8>(word >> 16),
                                                   static_cast<u8>(word >> 24)});
                        stencil.push_back(StencilPattern(px, py));
                    }
                }
                Upload(*backend, *image, width, height, ImageAspect::Depth, depth);
                Upload(*backend, *image, width, height, ImageAspect::Stencil, stencil);
                for (const Rect& rect : kRects) {
                    for (const bool with_stencil : {true, false}) {
                        INFO("masked " << masked << ", " << Name(s) << ", rect (" << rect.x << ", " << rect.y << ") " << rect.width
                                       << " x " << rect.height << (with_stencil ? ", D24S8" : ", D24") << (d32 ? " from D32S8" : ""));
                        const u32 bpp = with_stencil ? 4 : 3;
                        const std::vector<u8> got =
                            Readback(*backend, *image, rect, with_stencil ? PicaFormat::D24S8 : PicaFormat::D24, bpp, s);
                        // Compared by position: the depth's top 20 bits and the stencil byte exactly, the depth's low 4 bits
                        // within one of the pattern's 8.
                        int differing = 0;
                        std::string first;
                        for (u32 gy = 0; gy < rect.height; ++gy) {
                            for (u32 gx = 0; gx < rect.width; ++gx) {
                                const HostPixel h = Expected(s, rect, gx, gy);
                                const u8* p = got.data() + GuestOffset(rect.width, gx, gy, bpp);
                                const u32 d = u32{p[0]} | u32{p[1]} << 8 | u32{p[2]} << 16;
                                const u32 want = D24Pattern(h.x, h.y);
                                const bool depth_ok = (d >> 4) == (want >> 4) && (d & 0xF) >= 0x7 && (d & 0xF) <= 0x9;
                                const bool stencil_ok = !with_stencil || p[3] == StencilPattern(h.x, h.y);
                                if (depth_ok && stencil_ok) continue;
                                if (differing++ == 0) {
                                    first = "guest pixel (" + std::to_string(gx) + ", " + std::to_string(gy) + ") should be host pixel (" +
                                            std::to_string(h.x) + ", " + std::to_string(h.y) + ") and holds the depth of (" +
                                            std::to_string((d >> 14) & 0x3FF) + ", " + std::to_string((d >> 4) & 0x3FF) + ")";
                                }
                            }
                        }
                        CHECK_MESSAGE(differing == 0, differing << " guest pixels differ; the first: " << first);
                    }
                }
            }
        }
    }
}

// ---- the rect against the scaled image -----------------------------------------------------------------------------------------

// Catches a bounds check made with another mapping than the image's (g * N at a fraction, the other axis's scale, the rect's size
// without its offset): a rect that fits the image at the scale exactly is read, and one host column or row less is an error.
TEST_CASE("scaled_readback/a_rect_is_read_when_the_scaled_image_holds_it_exactly_and_is_an_error_one_host_pixel_short") {
    std::shared_ptr<Backend> backend = MakeBackend();
    if (!backend) return;
    for (const RenderScale s : kScales) {
        for (const Rect& rect : kRects) {
            INFO(Name(s) << ", rect (" << rect.x << ", " << rect.y << ") " << rect.width << " x " << rect.height);
            const u32 width = s.x.Host(static_cast<u32>(rect.x) + rect.width), height = s.y.Host(static_cast<u32>(rect.y) + rect.height);
            std::vector<u8> bytes(size_t(rect.width) * rect.height * 4);
            const std::shared_ptr<Image> exact = MakeImage(*backend, Format::Rgba8Unorm, width, height);
            const std::shared_ptr<Image> narrow = MakeImage(*backend, Format::Rgba8Unorm, width - 1, height);
            const std::shared_ptr<Image> short_ = MakeImage(*backend, Format::Rgba8Unorm, width, height - 1);
            Recorder rec = backend->BeginRecording();
            for (Image* image : {exact.get(), narrow.get(), short_.get()}) {
                ClearValue clear;
                clear.color = {0, 0, 0, 1};
                rec.ClearImage(*image, clear);
            }
            backend->WaitIdle(backend->Submit(std::move(rec)));
            const Result<void> fits = backend->ReadbackToGuest(*exact, rect, PicaFormat::Rgba8, bytes, s);
            CHECK_MESSAGE(fits.ok(), fits.error());
            CHECK_FALSE(backend->ReadbackToGuest(*narrow, rect, PicaFormat::Rgba8, bytes, s).ok());
            CHECK_FALSE(backend->ReadbackToGuest(*short_, rect, PicaFormat::Rgba8, bytes, s).ok());
        }
    }
}
