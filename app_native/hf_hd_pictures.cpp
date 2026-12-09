// Heavenfall: the mod's own HD pictures in the player's texture packs (hf_hd_pictures.h). Each step follows Heavenfall's
// core/install/hd_textures.py (adapt_pack and what it calls), named here where it is copied.
#include "hf_hd_pictures.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include <lodepng.h>

extern "C" {
#include "json.h"
}

// (the installer's sums operation for operation: a fused multiply-add would round otherwise, and a pixel could differ)
#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace hfhd {

namespace {

namespace fs = std::filesystem;
using u8 = unsigned char;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

constexpr int kScaleSample = 64;  // _pack_scale's sample: the pack's first pictures
constexpr std::size_t kPngWidthAt = 16;  // a PNG's width, big-endian, after its signature and IHDR's header
constexpr int kMaxDepth = 64;     // folders inside a pack (the renderer's ScanPack goes as deep)
constexpr std::size_t kMaxNotes = 6;  // the log's lines about what was left out, at most, then their count
constexpr const char* kMapFormat = "heavenfall.hd_pictures";
constexpr u64 kMapVersion = 1;

fs::path PathOf(const std::string& utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }
std::string Utf8(const fs::path& p) {
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}
std::string NameOf(const fs::path& p) { return Utf8(p.filename()); }

std::FILE* Open(const fs::path& p, const char* mode) {
#ifdef _WIN32
    const std::wstring wide(mode, mode + std::strlen(mode));
    return _wfopen(p.c_str(), wide.c_str());
#else
    return std::fopen(p.c_str(), mode);
#endif
}

bool ReadAll(const fs::path& p, std::string* out) {
    std::FILE* f = Open(p, "rb");
    if (f == nullptr) return false;
    out->clear();
    char chunk[1 << 16];
    std::size_t n = 0;
    while ((n = std::fread(chunk, 1, sizeof chunk, f)) > 0) out->append(chunk, n);
    const bool ok = !std::ferror(f);
    std::fclose(f);
    return ok;
}

// The width in a PNG's header (`_pack_scale`, `_picture_of`: the first 20 bytes; false when the file is shorter)
bool PngWidth(const fs::path& p, u32* width) {
    std::FILE* f = Open(p, "rb");
    if (f == nullptr) return false;
    u8 head[kPngWidthAt + 4];
    const bool ok = std::fread(head, 1, sizeof head, f) == sizeof head;
    std::fclose(f);
    if (ok) *width = u32{head[16]} << 24 | u32{head[17]} << 16 | u32{head[18]} << 8 | u32{head[19]};
    return ok;
}

int RoundHalfEven(double v) { return static_cast<int>(std::nearbyint(v)); }  // (Python's round)

// ---- the map (romfs/heavenfall_hd.json) ----------------------------------------------------------------------------

struct Json {
    std::string text;
    std::vector<JsonTok> toks;
    bool Parse() {
        for (std::size_t cap = 256;; cap *= 4) {
            toks.resize(cap);
            const int n = json_parse(text.data(), text.size(), toks.data(), static_cast<int>(cap));
            if (n == JSON_E_TOKENS && cap < text.size() + 16) continue;
            return n > 0;
        }
    }
    int Find(int obj, const char* key) const {
        return obj >= 0 && toks[obj].type == JT_OBJECT ? json_find(text.data(), toks.data(), obj, key) : -1;
    }
    bool Uint(int tok, u64* out) const { return tok >= 0 && json_uint(text.data(), &toks[tok], out) == 0; }
    bool String(int tok, std::string* out) const {
        if (tok < 0 || toks[tok].type != JT_STRING) return false;
        // (json_string wants room for its longest piece, four bytes, and the NUL past the text)
        std::vector<char> buf(static_cast<std::size_t>(toks[tok].end - toks[tok].start) + 8);
        if (json_string(text.data(), &toks[tok], buf.data(), buf.size()) < 0) return false;
        *out = buf.data();
        return true;
    }
    bool Hex(int tok, u64* out) const {
        std::string s;
        if (!String(tok, &s) || s.empty() || s.size() > 16) return false;
        u64 v = 0;
        for (char c : s) {
            const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (d < 0) return false;
            v = v << 4 | static_cast<u64>(d);
        }
        *out = v;
        return true;
    }
    // The items of the array token `arr` (none when it is no array)
    std::vector<int> Items(int arr) const {
        std::vector<int> out;
        if (arr < 0 || toks[arr].type != JT_ARRAY) return out;
        for (int i = arr + 1; i < toks[arr].next; i = toks[i].next) out.push_back(i);
        return out;
    }
    // Python's bool() of a value (pack.json's options)
    bool Truthy(int tok) const {
        const JsonTok& t = toks[tok];
        if (t.type == JT_OBJECT || t.type == JT_ARRAY) return t.size > 0;
        if (t.type == JT_STRING) return t.end > t.start;
        const std::string v = text.substr(static_cast<std::size_t>(t.start), static_cast<std::size_t>(t.end - t.start));
        if (v == "true") return true;
        if (v == "false" || v == "null") return false;
        return std::strtod(v.c_str(), nullptr) != 0.0;
    }
};

struct Texture {
    std::string name;
    u32 width = 0, height = 0, format = 0;  // the game's texture; the emulator's pixel format (its name's last number)
    u64 names[2] = {};                      // old naming, new naming
    std::size_t picture = 0;
    bool beside = false;  // drawn beside a game texture: only with the pack's picture of it, at its scale
    u32 beside_width = 0;
    u64 beside_names[2] = {};
};

struct Map {
    fs::path file;
    int default_scale = 4;
    std::set<std::string> keep;
    std::vector<Texture> textures;
    std::vector<std::string> pictures;  // base64
};

bool ReadMap(const fs::path& file, Map* m, std::string* error) {
    Json j;
    if (!ReadAll(file, &j.text)) return *error = "cannot be read", false;
    if (!j.Parse() || j.toks[0].type != JT_OBJECT) return *error = "not a JSON object", false;
    std::string format;
    u64 version = 0, scale = 0;
    if (!j.String(j.Find(0, "format"), &format) || format != kMapFormat || !j.Uint(j.Find(0, "version"), &version))
        return *error = std::string("not a ") + kMapFormat + " map", false;
    if (version != kMapVersion) return *error = "version " + std::to_string(version) + ", this program reads 1", false;
    if (!j.Uint(j.Find(0, "default_scale"), &scale) || scale < 1 || scale > 64) return *error = "no default_scale", false;
    m->file = file;
    m->default_scale = static_cast<int>(scale);
    const int keep = j.Find(0, "keep"), textures = j.Find(0, "textures"), pictures = j.Find(0, "pictures");
    if (keep < 0 || textures < 0 || pictures < 0 || j.toks[keep].type != JT_ARRAY || j.toks[textures].type != JT_ARRAY ||
        j.toks[pictures].type != JT_ARRAY)
        return *error = "keep, textures or pictures is no list", false;
    for (int k : j.Items(keep)) {
        std::string name;
        if (!j.String(k, &name)) return *error = "a kept name is no text", false;
        m->keep.insert(name);
    }
    for (int p : j.Items(pictures)) {
        std::string data;
        if (!j.String(p, &data)) return *error = "a picture is no text", false;
        m->pictures.push_back(std::move(data));
    }
    for (int t : j.Items(textures)) {
        Texture x;
        u64 width = 0, height = 0, format = 0, picture = 0;
        if (!j.String(j.Find(t, "texture"), &x.name) || !j.Uint(j.Find(t, "width"), &width) ||
            !j.Uint(j.Find(t, "height"), &height) || !j.Uint(j.Find(t, "pixel_format"), &format) ||
            !j.Hex(j.Find(t, "old"), &x.names[0]) || !j.Hex(j.Find(t, "new"), &x.names[1]) ||
            !j.Uint(j.Find(t, "picture"), &picture) || width == 0 || height == 0 || width > 4096 || height > 4096 ||
            picture >= m->pictures.size())
            return *error = "a texture's entry is not whole", false;
        x.width = static_cast<u32>(width), x.height = static_cast<u32>(height), x.format = static_cast<u32>(format);
        x.picture = static_cast<std::size_t>(picture);
        if (const int b = j.Find(t, "beside"); b >= 0) {
            u64 bw = 0;
            if (!j.Uint(j.Find(b, "width"), &bw) || bw == 0 || bw > 4096 || !j.Hex(j.Find(b, "old"), &x.beside_names[0]) ||
                !j.Hex(j.Find(b, "new"), &x.beside_names[1]))
                return *error = x.name + "'s beside is not whole", false;
            x.beside = true, x.beside_width = static_cast<u32>(bw);
        }
        m->textures.push_back(std::move(x));
    }
    return true;
}

bool Base64(const std::string& text, std::vector<u8>* out) {
    out->clear();
    u32 bits = 0;
    int have = 0;
    for (char c : text) {
        int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52
              : c == '+' ? 62 : c == '/' ? 63 : c == '=' ? -2 : -1;
        if (v == -2) break;
        if (v < 0) return false;
        bits = bits << 6 | static_cast<u32>(v), have += 6;
        if (have >= 8) out->push_back(static_cast<u8>(bits >> (have - 8))), have -= 8;
    }
    return !out->empty();
}

// ---- the pack -------------------------------------------------------------------------------------------------------

// A picture of the pack (`_pack_pictures`): a file named "tex1_<w>x<h>_<hash>_<format>..." with exactly one dot and
// "png" after it, the emulator's rule; anything may follow the format
struct Picture {
    u64 hash = 0;
    bool big = false;  // more than 16 hex digits: no texture's (but still the pack's picture)
    u32 width = 0;     // the game texture's, from the name
    fs::path path;
};

std::optional<Picture> PictureOf(const std::string& name) {
    const std::size_t dot = name.find('.');
    if (dot == std::string::npos || name.find('.', dot + 1) != std::string::npos || name.compare(dot + 1, std::string::npos, "png") != 0)
        return std::nullopt;
    if (name.compare(0, 5, "tex1_") != 0) return std::nullopt;
    std::size_t i = 5;
    auto digits = [&](u64* value) {
        const std::size_t from = i;
        u64 v = 0;
        while (i < dot && name[i] >= '0' && name[i] <= '9') v = std::min<u64>(v * 10 + static_cast<u64>(name[i] - '0'), 0xFFFFFFFFull), ++i;
        if (value) *value = v;
        return i > from;
    };
    Picture p;
    u64 width = 0;
    if (!digits(&width) || i >= dot || name[i++] != 'x' || !digits(nullptr) || i >= dot || name[i++] != '_') return std::nullopt;
    const std::size_t from = i;
    while (i < dot && std::isxdigit(static_cast<unsigned char>(name[i]))) ++i;
    if (i == from || i >= dot || name[i] != '_') return std::nullopt;
    const std::size_t hex_end = i++;
    if (!digits(nullptr)) return std::nullopt;
    std::size_t first = from;
    while (first + 1 < hex_end && name[first] == '0') ++first;  // (leading zeros: the same number)
    p.big = hex_end - first > 16;
    if (!p.big) p.hash = std::strtoull(name.substr(first, hex_end - first).c_str(), nullptr, 16);
    p.width = static_cast<u32>(width);
    return p;
}

// Every picture of the pack in `dir`, the first of each hash, in os.walk's order (a folder's files by name, then its
// folders by name, each the same way); our folder is left out at any depth
void Walk(const fs::path& dir, int depth, std::vector<Picture>* found, std::set<u64>* seen) {
    std::vector<std::pair<std::string, fs::path>> files, dirs;
    std::error_code ec;
    for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e2;
        const std::string name = NameOf(it->path());
        if (it->is_directory(e2)) {
            if (name != kFolder && !it->is_symlink(e2)) dirs.emplace_back(name, it->path());
        } else {
            files.emplace_back(name, it->path());
        }
    }
    std::sort(files.begin(), files.end());
    std::sort(dirs.begin(), dirs.end());
    for (auto& [name, path] : files) {
        std::optional<Picture> p = PictureOf(name);
        if (!p || (!p->big && !seen->insert(p->hash).second)) continue;
        p->path = path;
        found->push_back(std::move(*p));
    }
    if (depth >= kMaxDepth) return;
    for (auto& [name, path] : dirs) Walk(path, depth + 1, found, seen);
}

// (new naming, pictures stored upside down) of the pack: pack.json's options; without one, or a broken one, the
// emulator's old defaults (`_read_options`)
std::pair<bool, bool> ReadOptions(const fs::path& pack) {
    Json j;
    if (!ReadAll(pack / "pack.json", &j.text) || !j.Parse()) return {false, false};
    const int options = j.Find(0, "options");
    const int hash = j.Find(options, "use_new_hash"), flip = j.Find(options, "flip_png_files");
    if (hash < 0 || flip < 0) return {false, false};
    return {j.Truthy(hash), !j.Truthy(flip)};
}

// How many times bigger than the game's textures the pack draws them: the middle ratio of its first pictures
// (`_pack_scale`); `fallback` when none reads
int PackScale(const std::vector<Picture>& pictures, int fallback) {
    std::vector<double> ratios;
    for (std::size_t i = 0; i < pictures.size() && i < static_cast<std::size_t>(kScaleSample); ++i) {
        u32 width = 0;
        if (PngWidth(pictures[i].path, &width) && pictures[i].width != 0)
            ratios.push_back(static_cast<double>(width) / static_cast<double>(pictures[i].width));
    }
    if (ratios.empty()) return fallback;
    std::sort(ratios.begin(), ratios.end());
    return std::max(1, RoundHalfEven(ratios[ratios.size() / 2]));
}

// The packs under `root`, as the renderer reads them (HdTextures::Load)
std::vector<fs::path> PackFolders(const fs::path& root) {
    std::error_code ec;
    bool root_pack = fs::exists(root / "pack.json", ec);
    std::vector<fs::path> dirs;
    for (fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e2;
        const std::string name = NameOf(it->path());
        if (it->is_directory(e2)) {
            if (name != kFolder) dirs.push_back(it->path());
        } else if (it->is_regular_file(e2) && name.compare(0, 5, "tex1_") == 0) {
            root_pack = true;
        }
    }
    if (root_pack) return {root};
    std::sort(dirs.begin(), dirs.end());
    return dirs;
}

// ---- writing --------------------------------------------------------------------------------------------------------

std::string FileName(const Texture& t, u64 hash) {
    char name[96];
    std::snprintf(name, sizeof name, "tex1_%ux%u_%016llX_%u.png", t.width, t.height, static_cast<unsigned long long>(hash), t.format);
    return name;
}

// The copy is still right (`_is_current`): its name holds what the mod has, so only a newer source changes it
bool Current(const fs::path& target, const std::vector<fs::path>& sources) {
    std::error_code ec;
    if (!fs::is_regular_file(target, ec)) return false;
    const auto made = fs::last_write_time(target, ec);
    if (ec) return false;
    for (const fs::path& source : sources) {
        const auto when = fs::last_write_time(source, ec);
        if (ec || made < when) return false;
    }
    return true;
}

// Written beside the target first (its .tmp, a name of ours), then put in place: a stopped write leaves no picture the
// renderer would load (`_write`)
bool WritePng(const fs::path& target, const std::vector<u8>& rgba, u32 width, u32 height, std::string* error) {
    std::vector<u8> png;
    if (const unsigned rc = lodepng::encode(png, rgba, width, height); rc != 0) return *error = lodepng_error_text(rc), false;
    std::error_code ec;
    fs::create_directories(target.parent_path(), ec);
    fs::path part = target;
    part.replace_extension(".tmp");
    std::FILE* f = Open(part, "wb");
    if (f == nullptr) return *error = "cannot write " + Utf8(part), false;
    const bool wrote = std::fwrite(png.data(), 1, png.size(), f) == png.size();
    if (std::fclose(f) != 0 || !wrote) {
        fs::remove(part, ec);
        return *error = "cannot write " + Utf8(part), false;
    }
    fs::rename(part, target, ec);
    if (ec) {  // (a rename that does not replace: the old copy is ours, out of the way first)
        std::error_code e2;
        fs::remove(target, e2);
        fs::rename(part, target, ec);
    }
    if (ec) {
        fs::remove(part, ec);
        return *error = "cannot put " + Utf8(target) + " in place", false;
    }
    return true;
}

bool OurName(const std::string& name) {  // OUR_FILE: tex1_.*\.(png|tmp)
    auto ends = [&](const char* tail) { return name.size() >= 9 && name.compare(name.size() - 4, 4, tail) == 0; };
    return name.compare(0, 5, "tex1_") == 0 && (ends(".png") || ends(".tmp"));
}

// What we wrote in `folder` but what is wanted now and the installer's copies, and the folder once empty
// (`_remove_our_files`). Other files stay
int RemoveOurs(const fs::path& folder, const std::set<std::string>& wanted, const std::set<std::string>& keep) {
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) return 0;
    int removed = 0;
    std::vector<fs::path> gone;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e2;
        const std::string name = NameOf(it->path());
        if (it->is_regular_file(e2) && OurName(name) && !wanted.count(name) && !keep.count(name)) gone.push_back(it->path());
    }
    for (const fs::path& p : gone) removed += fs::remove(p, ec) ? 1 : 0;
    if (fs::is_empty(folder, ec) && !ec) fs::remove(folder, ec);
    return removed;
}

struct Decoded {
    bool tried = false, ok = false;
    u32 width = 0, height = 0;
    std::vector<u8> rgba;
};

}  // namespace

// ---- the resize (hd_textures.resize, _axis, _sample, _area_weights) ---------------------------------------------------

namespace {

struct Axis {
    int first, second;
    double weight;  // of the second
};

Axis AxisOf(double position, int size) {
    const int first = std::max(0, std::min(size - 1, static_cast<int>(std::floor(position))));
    return {first, std::min(size - 1, first + 1), std::max(0.0, std::min(1.0, position - first))};
}

void Sample(const std::vector<u8>& low, int width, const int (&x)[4], const int (&y)[4], const double (&w)[4], u8* out) {
    double alpha = 0.0, red = 0.0, green = 0.0, blue = 0.0;
    for (int i = 0; i < 4; ++i) {
        const std::size_t at = (static_cast<std::size_t>(y[i]) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x[i])) * 4;
        const double part = low[at + 3] * w[i];
        alpha += part;
        red += low[at] * part;
        green += low[at + 1] * part;
        blue += low[at + 2] * part;
    }
    if (alpha <= 0) {
        std::memset(out, 0, 4);
        return;
    }
    out[0] = static_cast<u8>(std::min(255, RoundHalfEven(red / alpha)));
    out[1] = static_cast<u8>(std::min(255, RoundHalfEven(green / alpha)));
    out[2] = static_cast<u8>(std::min(255, RoundHalfEven(blue / alpha)));
    out[3] = static_cast<u8>(std::min(255, RoundHalfEven(alpha)));
}

std::vector<std::vector<std::pair<int, double>>> AreaWeights(int size, int new_size) {
    const double step = static_cast<double>(size) / new_size;
    std::vector<std::vector<std::pair<int, double>>> weights(static_cast<std::size_t>(new_size));
    for (int cell = 0; cell < new_size; ++cell) {
        const double start = cell * step, end = (cell + 1) * step;
        const int last = std::min(size, static_cast<int>(std::ceil(end)));
        for (int old = static_cast<int>(start); old < last; ++old) {
            const double high = std::min(end, static_cast<double>(old + 1)), low = std::max(start, static_cast<double>(old));
            if (high > low) weights[static_cast<std::size_t>(cell)].emplace_back(old, (high - low) / step);
        }
    }
    return weights;
}

}  // namespace

std::vector<u8> Resize(const std::vector<u8>& rgba, int width, int height, int new_width, int new_height) {
    if (width == new_width && height == new_height) return rgba;
    std::vector<u8> out(static_cast<std::size_t>(new_width) * static_cast<std::size_t>(new_height) * 4, 0);
    if (new_width > width || new_height > height) {
        for (int y = 0; y < new_height; ++y) {
            const Axis ay = AxisOf((y + 0.5) * height / new_height - 0.5, height);
            for (int x = 0; x < new_width; ++x) {
                const Axis ax = AxisOf((x + 0.5) * width / new_width - 0.5, width);
                const int xs[4] = {ax.first, ax.second, ax.first, ax.second}, ys[4] = {ay.first, ay.first, ay.second, ay.second};
                const double fx = ax.weight, fy = ay.weight;
                const double ws[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
                Sample(rgba, width, xs, ys, ws, &out[(static_cast<std::size_t>(y) * new_width + x) * 4]);
            }
        }
        return out;
    }
    const auto columns = AreaWeights(width, new_width), lines = AreaWeights(height, new_height);
    std::vector<double> rows(static_cast<std::size_t>(height) * new_width * 4);  // each row shrunk: red, green, blue, alpha
    for (int y = 0; y < height; ++y) {
        const u8* row = &rgba[static_cast<std::size_t>(y) * width * 4];
        for (int nx = 0; nx < new_width; ++nx) {
            double red = 0.0, green = 0.0, blue = 0.0, alpha = 0.0;
            for (const auto& [x, weight] : columns[static_cast<std::size_t>(nx)]) {
                const double part = row[x * 4 + 3] * weight;
                red += row[x * 4] * part;
                green += row[x * 4 + 1] * part;
                blue += row[x * 4 + 2] * part;
                alpha += part;
            }
            double* cell = &rows[(static_cast<std::size_t>(y) * new_width + nx) * 4];
            cell[0] = red, cell[1] = green, cell[2] = blue, cell[3] = alpha;
        }
    }
    for (int ny = 0; ny < new_height; ++ny) {
        for (int nx = 0; nx < new_width; ++nx) {
            double red = 0.0, green = 0.0, blue = 0.0, alpha = 0.0;
            for (const auto& [y, weight] : lines[static_cast<std::size_t>(ny)]) {
                const double* cell = &rows[(static_cast<std::size_t>(y) * new_width + nx) * 4];
                red += cell[0] * weight;
                green += cell[1] * weight;
                blue += cell[2] * weight;
                alpha += cell[3] * weight;
            }
            if (alpha > 0) {
                u8* at = &out[(static_cast<std::size_t>(ny) * new_width + nx) * 4];
                at[0] = static_cast<u8>(std::min(255, RoundHalfEven(red / alpha)));
                at[1] = static_cast<u8>(std::min(255, RoundHalfEven(green / alpha)));
                at[2] = static_cast<u8>(std::min(255, RoundHalfEven(blue / alpha)));
                at[3] = static_cast<u8>(std::min(255, RoundHalfEven(alpha)));
            }
        }
    }
    return out;
}

std::string Outcome::Line() const {
    if (!map) return "the mod's HD pictures: no map in the mod";
    std::string line = "the mod's HD pictures: " + std::to_string(packs) + (packs == 1 ? " pack, " : " packs, ") +
                       std::to_string(written) + " written, " + std::to_string(kept) + " kept, " + std::to_string(removed) +
                       " removed";
    if (left_out) line += ", " + std::to_string(left_out) + " left out";
    return line;
}

Outcome Refresh(const std::string& mod_dir, const std::string& root) {
    Outcome o;
    std::error_code ec;
    const fs::path map_file = PathOf(mod_dir) / PathOf(kMapFile);
    if (mod_dir.empty() || !fs::is_regular_file(map_file, ec)) return o;
    Map map;
    std::string error;
    if (!ReadMap(map_file, &map, &error)) {
        o.notes.push_back(Utf8(map_file) + ": " + error + ": the packs are left as they are");
        return o;
    }
    o.map = true;
    if (root.empty() || !fs::is_directory(PathOf(root), ec)) return o;
    std::vector<Decoded> decoded(map.pictures.size());
    auto picture = [&](std::size_t index) -> const Decoded* {
        Decoded& d = decoded[index];
        if (!d.tried) {
            d.tried = true;
            std::vector<u8> png;
            unsigned w = 0, h = 0;
            d.ok = Base64(map.pictures[index], &png) && lodepng::decode(d.rgba, w, h, png) == 0;
            d.width = w, d.height = h;
        }
        return d.ok ? &d : nullptr;
    };
    for (const fs::path& pack : PackFolders(PathOf(root))) {
        ++o.packs;
        const fs::path generated = pack / kFolder;
        std::vector<Picture> pictures;
        std::set<u64> seen;
        Walk(pack, 0, &pictures, &seen);
        std::set<std::string> wanted;
        if (!pictures.empty()) {
            const auto [new_naming, upside_down] = ReadOptions(pack);
            const int naming = new_naming ? 1 : 0;
            std::unordered_map<u64, const Picture*> by_hash;
            for (const Picture& p : pictures)
                if (!p.big) by_hash.emplace(p.hash, &p);
            std::optional<int> pack_scale;
            for (const Texture& t : map.textures) {
                const u64 own = t.names[naming];
                if (by_hash.count(own)) continue;  // (the pack's own picture of it)
                const std::string name = FileName(t, own);
                const fs::path target = generated / PathOf(name);
                std::vector<fs::path> sources{map.file};
                int scale = 0;
                if (t.beside) {  // only with the pack's picture of that game texture, at its scale (`_picture_of`)
                    const auto found = by_hash.find(t.beside_names[naming]);
                    if (found == by_hash.end()) continue;
                    u32 width = 0;
                    if (!PngWidth(found->second->path, &width)) {
                        ++o.left_out, o.notes.push_back(t.name + ": " + Utf8(found->second->path) + " cannot be read");
                        continue;
                    }
                    scale = std::max(1, RoundHalfEven(static_cast<double>(width) / t.beside_width));
                    sources.push_back(found->second->path);
                } else {
                    if (!pack_scale) pack_scale = PackScale(pictures, map.default_scale);
                    scale = *pack_scale;
                }
                if (Current(target, sources)) {
                    wanted.insert(name), ++o.kept;
                    continue;
                }
                const Decoded* d = picture(t.picture);
                if (d == nullptr) {
                    ++o.left_out, o.notes.push_back(t.name + ": its picture cannot be read");
                    continue;
                }
                if (d->width % t.width || d->height % t.height || d->width / t.width != d->height / t.height) {
                    ++o.left_out, o.notes.push_back(t.name + ": its picture is not a whole multiple of the texture");
                    continue;
                }
                const u32 width = t.width * static_cast<u32>(scale), height = t.height * static_cast<u32>(scale);
                std::vector<u8> rgba = Resize(d->rgba, static_cast<int>(d->width), static_cast<int>(d->height),
                                              static_cast<int>(width), static_cast<int>(height));
                if (upside_down) {
                    const std::size_t row = static_cast<std::size_t>(width) * 4;
                    for (u32 y = 0; y < height / 2; ++y)
                        std::swap_ranges(rgba.begin() + y * row, rgba.begin() + (y + 1) * row, rgba.begin() + (height - 1 - y) * row);
                }
                if (!WritePng(target, rgba, width, height, &error)) {
                    ++o.left_out, o.notes.push_back(t.name + ": " + error);
                    continue;
                }
                wanted.insert(name), ++o.written;
            }
        }
        o.removed += RemoveOurs(generated, wanted, map.keep);
    }
    if (o.notes.size() > kMaxNotes) {  // (a folder the app cannot write to would fill the log at every start)
        const std::size_t more = o.notes.size() - kMaxNotes;
        o.notes.resize(kMaxNotes);
        o.notes.push_back("and " + std::to_string(more) + " more");
    }
    return o;
}

}  // namespace hfhd
