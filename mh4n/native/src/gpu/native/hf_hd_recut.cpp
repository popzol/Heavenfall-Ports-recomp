// Heavenfall (B434): the game's letters from a pack made on the game's update (hf_hd_recut.h).
#include "gpu/native/hf_hd_recut.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "../../common/utf8.h"
#include "hdpack/json.h"
#include "mh4n/log.h"

namespace mh4n::gpu::native::hf {
namespace {

constexpr const char* kLog = "GPU.HdTextures";
constexpr const char* kFormat = "heavenfall.hd_font";

bool Whole(const hdpack::Json* j, u32& out) {
    if (j == nullptr || j->type != hdpack::Json::Type::Number || j->number < 0 || j->number > 1e9 ||
        j->number != std::floor(j->number)) {
        return false;
    }
    out = static_cast<u32>(j->number);
    return true;
}

bool Names(const hdpack::Json* j, u64 out[2]) {
    if (j == nullptr || !j->IsObject()) return false;
    const char* keys[2] = {"old", "new"};
    for (int i = 0; i < 2; ++i) {
        const hdpack::Json* v = j->Find(keys[i]);
        if (v == nullptr || !v->IsString() || v->string.size() != 16) return false;
        char* end = nullptr;
        out[i] = std::strtoull(v->string.c_str(), &end, 16);
        if (end != v->string.c_str() + 16) return false;
    }
    return true;
}

// A cell's first pixel and pixel count along one side of a picture `scale` times the page, inside it (rounded half to
// even, as Heavenfall's installer does for the PC: core/install/hd_font.py _span)
void Span(u32 start, u32 size, double scale, u32 limit, u32& first, u32& count) {
    first = static_cast<u32>(std::min<double>(limit, std::nearbyint(start * scale)));
    count = static_cast<u32>(std::max<double>(0.0, std::min<double>(limit - first, std::nearbyint(size * scale))));
}

}  // namespace

std::optional<HdRecut> ParseHdRecut(const std::string& text, std::string& error) {
    const std::optional<hdpack::Json> json = hdpack::ParseJson(text, &error);
    if (!json) return std::nullopt;
    const hdpack::Json* format = json->Find("format");
    u32 version = 0;
    if (!json->IsObject() || format == nullptr || !format->IsString() || format->string != kFormat ||
        !Whole(json->Find("version"), version) || version != 1) {
        error = "not a heavenfall.hd_font map of version 1";
        return std::nullopt;
    }
    HdRecut recut;
    const hdpack::Json* rects = json->Find("rects");
    if (!Whole(json->Find("width"), recut.width) || !Whole(json->Find("height"), recut.height) || recut.width == 0 ||
        recut.height == 0 || !Names(json->Find("source"), recut.source) || !Names(json->Find("target"), recut.target) ||
        rects == nullptr || !rects->IsArray()) {
        error = "its page size, names or rectangles are missing";
        return std::nullopt;
    }
    for (const hdpack::Json& r : rects->array) {
        u32 v[6] = {};
        bool ok = r.IsArray() && r.array.size() == 6;
        for (std::size_t i = 0; ok && i < 6; ++i) ok = Whole(&r.array[i], v[i]);
        if (!ok || v[0] + v[4] > recut.width || v[2] + v[4] > recut.width || v[1] + v[5] > recut.height ||
            v[3] + v[5] > recut.height) {
            error = "a rectangle is not six numbers inside the page";
            return std::nullopt;
        }
        recut.rects.push_back(HdRecut::Rect{v[0], v[1], v[2], v[3], v[4], v[5]});
    }
    return recut;
}

std::optional<HdRecut> ReadHdRecut() {
    const char* path = std::getenv("MH4N_HD_RECUT");
    if (path == nullptr || *path == '\0') return std::nullopt;
    std::ifstream in(utf8::PathFromUtf8(path), std::ios::binary);
    std::ostringstream text;
    std::string error = "cannot be read";
    std::optional<HdRecut> recut;
    if (in && (text << in.rdbuf())) recut = ParseHdRecut(text.str(), error);
    if (recut) {
        MH4N_LOG(Info, kLog, "MH4N_HD_RECUT {}: the letters' page ({} glyphs) from a pack's picture of the update's page "
                             "where the pack has none of the game's", path, recut->rects.size());
    } else {
        MH4N_LOG(Warning, kLog, "MH4N_HD_RECUT {}: {}; not used", path, error);
    }
    return recut;
}

void ApplyHdRecut(const HdRecut& recut, std::vector<u8>& rgba, u32 width, u32 height) {
    std::vector<u8> out(static_cast<std::size_t>(width) * height * 4, 0);
    if (rgba.size() != out.size()) return;  // (not the picture's size: left as it is)
    {
        const double sx = static_cast<double>(width) / recut.width, sy = static_cast<double>(height) / recut.height;
        const std::size_t row = static_cast<std::size_t>(width) * 4;
        for (const HdRecut::Rect& r : recut.rects) {
            u32 from_x, pixels, to_x, to_pixels, from_y, lines, to_y, to_lines;
            Span(r.from_x, r.width, sx, width, from_x, pixels);
            Span(r.to_x, r.width, sx, width, to_x, to_pixels);
            Span(r.from_y, r.height, sy, height, from_y, lines);
            Span(r.to_y, r.height, sy, height, to_y, to_lines);
            pixels = std::min(pixels, to_pixels), lines = std::min(lines, to_lines);
            for (u32 line = 0; line < lines; ++line) {
                std::copy_n(rgba.data() + (from_y + line) * row + std::size_t{from_x} * 4, std::size_t{pixels} * 4,
                            out.data() + (to_y + line) * row + std::size_t{to_x} * 4);
            }
        }
    }
    rgba = std::move(out);
}

}  // namespace mh4n::gpu::native::hf
