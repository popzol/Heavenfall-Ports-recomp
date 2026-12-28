// Heavenfall (B434): the mod's font page drawn from a pack's picture of the update's page (gpu/native/hf_hd_recut.h). A pack
// made here of synthetic PNGs: one game texture stands for the update's page, another for the mod's, and a map moves cells
// between them. Catches a pack with only the update's picture leaving the mod's letters at the game's own size, a pack
// with its own picture of the mod's page losing it to the recut, and the half size (MH4N_HD_SCALE=half) cutting the cells
// in the wrong place. No real pack or game file is read.
#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include <doctest/doctest.h>
#include <fmt/format.h>
#include <lodepng.h>

#include "gpu/native/hd_textures.h"
#include "gpu/native/hf_hd_recut.h"
#include "gpu/texture/hash.h"

using namespace mh4n;
using namespace mh4n::gpu;
namespace fs = std::filesystem;

namespace {

void SetEnv(const char* name, const char* value) {
#if defined(_WIN32)
    _putenv_s(name, value != nullptr ? value : "");
#else
    if (value != nullptr) setenv(name, value, 1);
    else unsetenv(name);
#endif
}

constexpr u32 kW = 16, kH = 8;  // the pages' size, in texels

struct Page {
    std::vector<u8> data;
    texture::CustomHashes hashes;
};
Page MakePage(u8 seed) {
    Page p;
    p.data.resize(std::size_t{kW} * kH * 4);
    for (std::size_t i = 0; i < p.data.size(); ++i) p.data[i] = static_cast<u8>(seed + i * 7);
    const auto h = texture::ComputeCustomHashes(p.data.data(), p.data.size(), kW, kH, texture::Format::RGBA8);
    REQUIRE(h.has_value());
    p.hashes = *h;
    return p;
}

// A pack file for `page`, `scale` times its size: each pixel's red is its x, green its y, alpha 255 (blue `tag`)
void WritePicture(const fs::path& pack, const Page& page, u32 scale, u8 tag) {
    const u32 w = kW * scale, h = kH * scale;
    std::vector<u8> png(std::size_t{w} * h * 4);
    for (u32 y = 0; y < h; ++y) {
        for (u32 x = 0; x < w; ++x) {
            u8* p = png.data() + (std::size_t{y} * w + x) * 4;
            p[0] = static_cast<u8>(x), p[1] = static_cast<u8>(y), p[2] = tag, p[3] = 255;
        }
    }
    const fs::path file = pack / (texture::CustomTextureStem(kW, kH, page.hashes.old_hash, texture::Format::RGBA8) + ".png");
    REQUIRE(lodepng::encode(file.string(), png, w, h) == 0);
}

// The map: the update's cell (8, 0) 4x4 into the mod's (0, 4), and (12, 4) 2x2 into (14, 0)
std::string MapText(const Page& update, const Page& mod) {
    return fmt::format("{{\"format\": \"heavenfall.hd_font\", \"version\": 1, \"width\": {}, \"height\": {}, "
                       "\"source\": {{\"old\": \"{:016X}\", \"new\": \"{:016X}\"}}, "
                       "\"target\": {{\"old\": \"{:016X}\", \"new\": \"{:016X}\"}}, \"rects\": [\n"
                       "  [8, 0, 0, 4, 4, 4],\n  [12, 4, 14, 0, 2, 2]\n]}}\n",
                       kW, kH, update.hashes.old_hash, update.hashes.new_hash, mod.hashes.old_hash, mod.hashes.new_hash);
}

fs::path FreshDir(const char* name) {
    const fs::path dir = fs::temp_directory_path() / name;
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir / "pack");
    return dir;
}

}  // namespace

TEST_CASE("Heavenfall B434: the map is read, and a map of another format or outside the page is refused") {
    const Page update = MakePage(1), mod = MakePage(2);
    std::string error;
    const auto recut = native::hf::ParseHdRecut(MapText(update, mod), error);
    REQUIRE(recut.has_value());
    CHECK(recut->width == kW);
    CHECK(recut->source[0] == update.hashes.old_hash);
    CHECK(recut->target[1] == mod.hashes.new_hash);
    REQUIRE(recut->rects.size() == 2);
    CHECK(recut->rects[1].to_x == 14);

    std::string other = MapText(update, mod);
    other.replace(other.find("heavenfall.hd_font"), 18, "something.else");
    CHECK_FALSE(native::hf::ParseHdRecut(other, error).has_value());
    std::string outside = MapText(update, mod);
    outside.replace(outside.find("[12, 4, 14, 0, 2, 2]"), 20, "[12, 4, 15, 0, 2, 2]");
    CHECK_FALSE(native::hf::ParseHdRecut(outside, error).has_value());
}

TEST_CASE("Heavenfall B434: a pack with only the update's page draws the mod's page from it, recut; its own picture wins") {
    const fs::path dir = FreshDir("mh4n_hf_hd_recut_test");
    const fs::path pack = dir / "pack";
    const Page update = MakePage(1), mod = MakePage(2);
    WritePicture(pack, update, 4, 7);
    {
        std::ofstream(dir / "hd_font.json", std::ios::binary) << MapText(update, mod);
    }
    SetEnv("MH4N_HD_RECUT", (dir / "hd_font.json").string().c_str());

    for (const bool half : {false, true}) {
        CAPTURE(half);
        SetEnv("MH4N_HD_SCALE", half ? "half" : nullptr);
        native::HdTextures hd;
        hd.Load(dir.string(), /*sync=*/true);
        const u32 s = half ? 2 : 4;  // the picture's scale as drawn

        const auto* r = hd.Find(2, mod.data.data(), mod.data.size(), kW, kH, texture::Format::RGBA8);
        REQUIRE(r != nullptr);
        REQUIRE(r->width == kW * s);
        std::vector<u8> rgba;
        REQUIRE(hd.TakePixels(*r, rgba) == native::HdTextures::Take::Ready);
        REQUIRE(rgba.size() == std::size_t{r->width} * r->height * 4);
        const auto at = [&](u32 x, u32 y) { return rgba.data() + (std::size_t{y} * r->width + x) * 4; };
        // the first cell: the mod's (0, 4) holds the update's (8, 0); at half size each pixel is the average of two
        // columns and two rows of the file (red x, green y: the halves' sum of x / 2 + 0.5, rounded)
        const auto file_x = [&](u32 x) { return half ? 2 * x + 1 : x; };
        CHECK(at(0, 4 * s)[0] == file_x(8 * s));
        CHECK(at(0, 4 * s)[1] == file_x(0));
        CHECK(at(4 * s - 1, 8 * s - 1)[0] == file_x(12 * s - 1));
        CHECK(at(0, 4 * s)[3] == 255);
        // the second: the mod's (14, 0) holds the update's (12, 4)
        CHECK(at(14 * s, 0)[0] == file_x(12 * s));
        CHECK(at(14 * s, 0)[1] == file_x(4 * s));
        // and nothing else: the rest is transparent
        CHECK(at(4 * s, 4 * s)[3] == 0);
        CHECK(at(0, 0)[3] == 0);
        CHECK(at(14 * s - 1, 0)[3] == 0);

        // the update's own page is the file as it is
        const auto* u = hd.Find(1, update.data.data(), update.data.size(), kW, kH, texture::Format::RGBA8);
        REQUIRE(u != nullptr);
        REQUIRE(hd.TakePixels(*u, rgba) == native::HdTextures::Take::Ready);
        CHECK(rgba[3] == 255);
    }

    SetEnv("MH4N_HD_SCALE", nullptr);
    // Close once with a request still queued or decoding, then reopen the same pack.
    // The second request must still get the recut pixels after upload space becomes available.
    for (bool close_early : {true, false}) {
        native::HdTextures async;
        async.Load(dir.string());
        const auto* request = async.Find(2, mod.data.data(), mod.data.size(), kW, kH, texture::Format::RGBA8);
        REQUIRE(request != nullptr);
        std::vector<u8> pixels;
        using Take = native::HdTextures::Take;
        REQUIRE(async.TakePixels(*request, pixels, false) == Take::Pending);
        CHECK(pixels.empty());
        if (close_early) continue;
        auto result = async.TakePixels(*request, pixels);
        for (int i = 0; result == Take::Pending && i < 1000; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            result = async.TakePixels(*request, pixels);
        }
        REQUIRE(result == Take::Ready);
        std::vector<u8> reference;
        REQUIRE(async.Pixels(*request, reference));
        CHECK(pixels == reference);
    }

    // a pack with its own picture of the mod's page: drawn as it is, not recut
    WritePicture(pack, mod, 2, 9);
    native::HdTextures hd;
    hd.Load(dir.string(), /*sync=*/true);
    const auto* r = hd.Find(2, mod.data.data(), mod.data.size(), kW, kH, texture::Format::RGBA8);
    REQUIRE(r != nullptr);
    CHECK(r->width == kW * 2);
    std::vector<u8> rgba;
    REQUIRE(hd.TakePixels(*r, rgba) == native::HdTextures::Take::Ready);
    CHECK(rgba[2] == 9);
    CHECK(rgba[3] == 255);

    SetEnv("MH4N_HD_RECUT", nullptr);
    std::error_code ec;
    fs::remove_all(dir, ec);
}
