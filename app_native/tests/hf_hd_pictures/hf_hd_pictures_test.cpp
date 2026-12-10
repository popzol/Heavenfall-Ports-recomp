// Host tests of hf_hd_pictures (the mod's own HD pictures written into the player's texture packs after the program or
// the app updated the mod itself): plain C++20, no framework, synthetic packs and maps. Build and run: run.sh here.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include <lodepng.h>

#include "hf_hd_pictures.h"

namespace fs = std::filesystem;
using u8 = unsigned char;

static int failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

static fs::path g_work;

// ---- helpers ----------------------------------------------------------------------------------------------------------

static std::vector<u8> Solid(u8 r, u8 g, u8 b, u8 a, unsigned w, unsigned h) {
    std::vector<u8> out;
    for (unsigned i = 0; i < w * h; ++i) out.insert(out.end(), {r, g, b, a});
    return out;
}

// A picture whose top half is one colour and bottom half another (to see which way up it was written)
static std::vector<u8> TopBottom(unsigned w, unsigned h) {
    std::vector<u8> out = Solid(255, 255, 255, 255, w, h / 2), low = Solid(255, 0, 0, 255, w, h - h / 2);
    out.insert(out.end(), low.begin(), low.end());
    return out;
}

static std::vector<u8> Png(const std::vector<u8>& rgba, unsigned w, unsigned h) {
    std::vector<u8> png;
    lodepng::encode(png, rgba, w, h);
    return png;
}

static void WriteFile(const fs::path& p, const std::vector<u8>& data) {
    fs::create_directories(p.parent_path());
    std::FILE* f = std::fopen(p.string().c_str(), "wb");
    std::fwrite(data.data(), 1, data.size(), f);
    std::fclose(f);
}
static void WriteText(const fs::path& p, const std::string& text) { WriteFile(p, std::vector<u8>(text.begin(), text.end())); }

static bool Decode(const fs::path& p, std::vector<u8>* rgba, unsigned* w, unsigned* h) {
    return lodepng::decode(*rgba, *w, *h, p.string()) == 0;
}

static std::string Base64(const std::vector<u8>& data) {
    static const char* abc = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (std::size_t i = 0; i < data.size(); i += 3) {
        const unsigned v = data[i] << 16 | (i + 1 < data.size() ? data[i + 1] << 8 : 0) | (i + 2 < data.size() ? data[i + 2] : 0);
        out += abc[v >> 18 & 63], out += abc[v >> 12 & 63];
        out += i + 1 < data.size() ? abc[v >> 6 & 63] : '=';
        out += i + 2 < data.size() ? abc[v & 63] : '=';
    }
    return out;
}

// Texture "ours" (16x16, pixel format 4; old name 00000000000000A1, new 00000000000000B1) with a 64x64 picture, and
// "mark" (8x8, format 9; old 00000000000000A2, new 00000000000000B2) beside the game texture whose names are
// 00000000000000C1 / 00000000000000D1 and width 32, with a 32x32 picture
struct MapSpec {
    std::string format = "heavenfall.hd_pictures";
    int version = 1;
    std::vector<std::string> keep;
    std::vector<u8> ours = Png(TopBottom(64, 64), 64, 64);
    std::vector<u8> mark = Png(Solid(0, 0, 255, 255, 32, 32), 32, 32);
};
static const char* kOurs[2] = {"tex1_16x16_00000000000000A1_4.png", "tex1_16x16_00000000000000B1_4.png"};
static const char* kMark[2] = {"tex1_8x8_00000000000000A2_9.png", "tex1_8x8_00000000000000B2_9.png"};
static const char* kGame[2] = {"tex1_32x32_00000000000000C1_4.png", "tex1_32x32_00000000000000D1_4.png"};

static fs::path MakeMod(const fs::path& dir, const MapSpec& s = MapSpec()) {
    std::string keep;
    for (const std::string& k : s.keep) keep += (keep.empty() ? "\"" : ", \"") + k + "\"";
    const std::string text =
        "{\"format\": \"" + s.format + "\", \"version\": " + std::to_string(s.version) + ", \"default_scale\": 4, \"keep\": [" +
        keep + "], \"textures\": [\n"
        "  {\"texture\": \"ours\", \"width\": 16, \"height\": 16, \"pixel_format\": 4, \"old\": \"00000000000000A1\", "
        "\"new\": \"00000000000000B1\", \"picture\": 0},\n"
        "  {\"texture\": \"mark\", \"width\": 8, \"height\": 8, \"pixel_format\": 9, \"old\": \"00000000000000A2\", "
        "\"new\": \"00000000000000B2\", \"beside\": {\"width\": 32, \"old\": \"00000000000000C1\", \"new\": \"00000000000000D1\"}, "
        "\"picture\": 1}\n"
        "], \"pictures\": [\n  \"" + Base64(s.ours) + "\",\n  \"" + Base64(s.mark) + "\"\n]}\n";
    WriteText(dir / "romfs" / "heavenfall_hd.json", text);
    return dir;
}

// A pack folder with `count` pictures of other textures at `scale` (16x16 textures), named in the old naming
static void AddPictures(const fs::path& pack, int count, unsigned scale, int first = 0x100) {
    for (int i = 0; i < count; ++i) {
        char name[64];
        std::snprintf(name, sizeof name, "tex1_16x16_%016X_4.png", first + i);
        WriteFile(pack / "UI" / name, Png(Solid(0, 255, 0, 255, 16 * scale, 16 * scale), 16 * scale, 16 * scale));
    }
}

static fs::path Fresh(const char* name) {
    const fs::path p = g_work / name;
    std::error_code ec;
    fs::remove_all(p, ec);
    fs::create_directories(p);
    return p;
}

static std::string U(const fs::path& p) {
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}

static void Age(const fs::path& p, int seconds) {  // the file's time moved `seconds` into the past
    fs::last_write_time(p, fs::last_write_time(p) - std::chrono::seconds(seconds));
}

// ---- the resize: the installer's, byte for byte --------------------------------------------------------------------------

static std::uint64_t Fnv(const std::vector<u8>& data) {
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (u8 b : data) h = (h ^ b) * 0x100000001B3ull;
    return h;
}

static void TestResizeIsTheInstallers() {
    // the same picture as Heavenfall's check: an LCG's bytes, every fifth pixel transparent; the checksums are those
    // of core/install/hd_textures.py resize (Python) for each size
    std::vector<u8> src;
    std::uint32_t x = 12345;
    for (int i = 0; i < 7 * 5; ++i) {
        u8 px[4];
        for (u8& b : px) x = (x * 1103515245u + 12345u) & 0x7FFFFFFFu, b = static_cast<u8>(x >> 16 & 0xFF);
        if (i % 5 == 0) px[3] = 0;
        src.insert(src.end(), px, px + 4);
    }
    CHECK(Fnv(src) == 0x94CD573CE0E2898Eull);
    CHECK(Fnv(hfhd::Resize(src, 7, 5, 28, 20)) == 0x49175B0DAE41D1D6ull);
    CHECK(Fnv(hfhd::Resize(src, 7, 5, 17, 13)) == 0x922EC45BAC1B417Full);
    CHECK(Fnv(hfhd::Resize(src, 7, 5, 3, 2)) == 0xF8F15BEA8A1BAFB2ull);
    CHECK(Fnv(hfhd::Resize(src, 7, 5, 5, 5)) == 0xD0737325021A3824ull);
    CHECK(Fnv(hfhd::Resize(src, 7, 5, 7, 5)) == 0x94CD573CE0E2898Eull);
}

// ---- writing ------------------------------------------------------------------------------------------------------------

static void TestAPackGetsOurPictureAtItsScaleInTheOldNaming() {
    const fs::path dir = Fresh("old_naming");
    const fs::path mod = MakeMod(dir / "mod"), pack = dir / "textures" / "0004000000126300";
    AddPictures(pack, 3, 4);
    const hfhd::Outcome o = hfhd::Refresh(U(mod), U(dir / "textures"));
    CHECK(o.map && o.packs == 1 && o.written == 1 && o.left_out == 0);
    if (failures) {
        std::printf("%s\n", o.Line().c_str());
        for (const std::string& n : o.notes) std::printf("  %s\n", n.c_str());
    }
    std::vector<u8> rgba;
    unsigned w = 0, h = 0;
    CHECK(Decode(pack / "heavenfall_hd" / kOurs[0], &rgba, &w, &h) && w == 64 && h == 64);
    CHECK(rgba.size() == 64 * 64 * 4 && rgba[0] == 255 && rgba[1] == 255 && rgba[(63 * 64) * 4 + 1] == 0);  // upright
    CHECK(!fs::exists(pack / "heavenfall_hd" / kMark[0]));  // (the pack has no picture of the game texture it is beside)
}

static void TestAPackOfTheNewNamingStoredUpsideDownGetsItsNamesAndWay() {
    const fs::path dir = Fresh("new_naming");
    const fs::path mod = MakeMod(dir / "mod"), pack = dir / "textures" / "pack";
    AddPictures(pack, 2, 2);
    WriteText(pack / "pack.json", "{\"options\": {\"skip_mipmap\": false, \"flip_png_files\": false, \"use_new_hash\": true}}");
    const hfhd::Outcome o = hfhd::Refresh(U(mod), U(dir / "textures"));
    CHECK(o.written == 1 && !fs::exists(pack / "heavenfall_hd" / kOurs[0]));
    std::vector<u8> rgba;
    unsigned w = 0, h = 0;
    CHECK(Decode(pack / "heavenfall_hd" / kOurs[1], &rgba, &w, &h) && w == 32 && h == 32);  // the pack's 2x
    CHECK(rgba.size() == 32 * 32 * 4 && rgba[1] == 0 && rgba[(31 * 32) * 4 + 1] == 255);     // the bottom's rows first
}

static void TestABrokenPackJsonIsReadAsTheEmulatorsOldDefaults() {
    const fs::path dir = Fresh("broken_json");
    const fs::path mod = MakeMod(dir / "mod"), pack = dir / "textures" / "pack";
    AddPictures(pack, 1, 4);
    WriteText(pack / "pack.json", "{\"options\": {\"use_new_hash\": true}}");  // (flip_png_files missing: the installer's KeyError)
    hfhd::Refresh(U(mod), U(dir / "textures"));
    CHECK(fs::exists(pack / "heavenfall_hd" / kOurs[0]) && !fs::exists(pack / "heavenfall_hd" / kOurs[1]));
}

static void TestABesidePictureNeedsThePacksPictureOfThatTextureAndTakesItsScale() {
    const fs::path dir = Fresh("beside");
    const fs::path mod = MakeMod(dir / "mod"), pack = dir / "textures" / "pack";
    AddPictures(pack, 3, 4);                                               // the pack at 4x...
    WriteFile(pack / "UI" / kGame[0], Png(Solid(9, 9, 9, 255, 64, 64), 64, 64));  // ...but the game texture at 2x
    const hfhd::Outcome o = hfhd::Refresh(U(mod), U(dir / "textures"));
    CHECK(o.written == 2);
    std::vector<u8> rgba;
    unsigned w = 0, h = 0;
    CHECK(Decode(pack / "heavenfall_hd" / kMark[0], &rgba, &w, &h) && w == 16 && h == 16);
    CHECK(rgba.size() >= 4 && rgba[2] == 255);
}

static void TestThePacksOwnPictureOfOursWinsAndOurOldCopyGoes() {
    const fs::path dir = Fresh("own_picture");
    const fs::path mod = MakeMod(dir / "mod"), pack = dir / "textures" / "pack";
    AddPictures(pack, 1, 4);
    hfhd::Refresh(U(mod), U(dir / "textures"));
    CHECK(fs::exists(pack / "heavenfall_hd" / kOurs[0]));
    WriteFile(pack / "UI" / kOurs[0], Png(Solid(1, 2, 3, 255, 64, 64), 64, 64));
    const hfhd::Outcome o = hfhd::Refresh(U(mod), U(dir / "textures"));
    CHECK(o.written == 0 && o.removed == 1 && !fs::exists(pack / "heavenfall_hd"));
    CHECK(fs::exists(pack / "UI" / kOurs[0]));  // the pack's own file is never touched
}

static void TestAPackWithoutPicturesGetsNoneAndLosesOursButNotOtherFiles() {
    const fs::path dir = Fresh("no_pictures");
    const fs::path mod = MakeMod(dir / "mod"), pack = dir / "textures" / "pack";
    WriteFile(pack / "readme.txt", {'h', 'i'});
    WriteFile(pack / "heavenfall_hd" / kOurs[0], Png(Solid(0, 0, 0, 255, 64, 64), 64, 64));  // (ours: not the pack's picture)
    WriteFile(pack / "heavenfall_hd" / "notes.txt", {'x'});
    const hfhd::Outcome o = hfhd::Refresh(U(mod), U(dir / "textures"));
    CHECK(o.written == 0 && o.removed == 1);
    CHECK(!fs::exists(pack / "heavenfall_hd" / kOurs[0]) && fs::exists(pack / "heavenfall_hd" / "notes.txt"));
    CHECK(fs::exists(pack / "readme.txt"));
}

static void TestTheInstallersCopiesStayAndOldOnesGo() {
    const fs::path dir = Fresh("keep");
    MapSpec spec;
    spec.keep = {"tex1_1024x1024_4C512887312E1BC2_11.png"};
    const fs::path mod = MakeMod(dir / "mod", spec), pack = dir / "textures" / "pack";
    AddPictures(pack, 1, 4);
    const fs::path ours = pack / "heavenfall_hd";
    WriteFile(ours / "tex1_1024x1024_4C512887312E1BC2_11.png", {'k'});  // the installer's letters
    WriteFile(ours / "tex1_16x16_0000000000000F00_4.png", {'o'});        // an earlier release's texture
    WriteFile(ours / "tex1_16x16_0000000000000F01_4.tmp", {'t'});        // a write cut short
    const hfhd::Outcome o = hfhd::Refresh(U(mod), U(dir / "textures"));
    CHECK(o.written == 1 && o.removed == 2);
    CHECK(fs::exists(ours / "tex1_1024x1024_4C512887312E1BC2_11.png") && fs::exists(ours / kOurs[0]));
    CHECK(!fs::exists(ours / "tex1_16x16_0000000000000F00_4.png") && !fs::exists(ours / "tex1_16x16_0000000000000F01_4.tmp"));
}

static void TestACopyNewerThanTheMapStaysAndAnOlderOneIsMadeAgain() {
    const fs::path dir = Fresh("current");
    const fs::path mod = MakeMod(dir / "mod"), pack = dir / "textures" / "pack";
    AddPictures(pack, 1, 4);
    const fs::path copy = pack / "heavenfall_hd" / kOurs[0];
    WriteFile(copy, {'s', 't', 'a', 'y'});  // newer than the map: kept as it is
    hfhd::Outcome o = hfhd::Refresh(U(mod), U(dir / "textures"));
    CHECK(o.kept == 1 && o.written == 0 && fs::file_size(copy) == 4);
    Age(copy, 3600);  // the mod updated since (its map newer than the copy): made again
    o = hfhd::Refresh(U(mod), U(dir / "textures"));
    CHECK(o.written == 1 && fs::file_size(copy) > 4);
}

static void TestEachPackOfTheFolderGetsItsOwnAndARootPackItsFolder() {
    const fs::path dir = Fresh("packs");
    const fs::path mod = MakeMod(dir / "mod");
    AddPictures(dir / "textures" / "0004000000126100", 1, 2);  // the European game's pack, 2x
    AddPictures(dir / "textures" / "0004000000126300", 1, 4);  // the American game's, 4x
    const hfhd::Outcome o = hfhd::Refresh(U(mod), U(dir / "textures"));
    CHECK(o.packs == 2 && o.written == 2);
    std::vector<u8> rgba;
    unsigned w = 0, h = 0;
    CHECK(Decode(dir / "textures" / "0004000000126100" / "heavenfall_hd" / kOurs[0], &rgba, &w, &h) && w == 32);
    CHECK(Decode(dir / "textures" / "0004000000126300" / "heavenfall_hd" / kOurs[0], &rgba, &w, &h) && w == 64);
    // a folder of packs that is itself a pack (tex1_ files at its top): one pack, ours inside it
    const fs::path root = dir / "root";
    WriteFile(root / kGame[0], Png(Solid(9, 9, 9, 255, 128, 128), 128, 128));
    WriteFile(root / "sub" / "tex1_16x16_0000000000000300_4.png", Png(Solid(0, 0, 0, 255, 64, 64), 64, 64));
    const hfhd::Outcome r = hfhd::Refresh(U(mod), U(root));
    CHECK(r.packs == 1 && r.written == 2 && fs::exists(root / "heavenfall_hd" / kMark[0]) && !fs::exists(root / "sub" / "heavenfall_hd"));
}

static void TestNoMapOrAMapOfAnotherVersionLeavesThePacksAlone() {
    const fs::path dir = Fresh("no_map");
    const fs::path pack = dir / "textures" / "pack";
    AddPictures(pack, 1, 4);
    WriteFile(pack / "heavenfall_hd" / kOurs[0], {'o'});
    fs::create_directories(dir / "mod");
    hfhd::Outcome o = hfhd::Refresh(U(dir / "mod"), U(dir / "textures"));  // (an older release: no map)
    CHECK(!o.map && o.packs == 0 && fs::exists(pack / "heavenfall_hd" / kOurs[0]));
    MapSpec newer;
    newer.version = 2;
    o = hfhd::Refresh(U(MakeMod(dir / "mod", newer)), U(dir / "textures"));
    CHECK(!o.map && o.notes.size() == 1 && fs::exists(pack / "heavenfall_hd" / kOurs[0]));
}

static void TestAPictureThatIsNotAWholeMultipleIsLeftOut() {
    const fs::path dir = Fresh("odd");
    MapSpec spec;
    spec.ours = Png(Solid(1, 1, 1, 255, 50, 40), 50, 40);
    const fs::path mod = MakeMod(dir / "mod", spec), pack = dir / "textures" / "pack";
    AddPictures(pack, 1, 4);
    const hfhd::Outcome o = hfhd::Refresh(U(mod), U(dir / "textures"));
    CHECK(o.written == 0 && o.left_out == 1 && !fs::exists(pack / "heavenfall_hd"));
}

static void TestAFolderThatCannotBeWrittenLeavesThePicturesOutAndThePackAsItIs() {
    const fs::path dir = Fresh("unwritable");
    const fs::path mod = MakeMod(dir / "mod"), pack = dir / "textures" / "pack";
    AddPictures(pack, 1, 4);
    WriteFile(pack / "UI" / kGame[0], Png(Solid(9, 9, 9, 255, 64, 64), 64, 64));
    WriteFile(pack / "heavenfall_hd", {'f'});  // (a file where our folder goes)
    const hfhd::Outcome o = hfhd::Refresh(U(mod), U(dir / "textures"));
    CHECK(o.written == 0 && o.left_out == 2 && o.notes.size() == 2);
    CHECK(fs::is_regular_file(pack / "heavenfall_hd") && fs::file_size(pack / "heavenfall_hd") == 1);
}

static void TestNamesTheEmulatorIgnoresAreNoPictureOfThePack() {
    const fs::path dir = Fresh("ignored");
    const fs::path mod = MakeMod(dir / "mod"), pack = dir / "textures" / "pack";
    const std::vector<u8> png = Png(Solid(0, 0, 0, 255, 64, 64), 64, 64);
    WriteFile(pack / "tex1_16x16_0000000000000100_4.PNG", png);         // (not "png")
    WriteFile(pack / "tex1_16x16_0000000000000101_4.norm.png", png);    // (a normal map: three parts)
    WriteFile(pack / "MHGU-tex1_16x16_0000000000000102_4.png", png);    // (not at the name's start)
    CHECK(hfhd::Refresh(U(mod), U(dir / "textures")).written == 0);
    WriteFile(pack / "tex1_16x16_0000000000000103_4_mip0.png", png);    // (anything may follow the format)
    CHECK(hfhd::Refresh(U(mod), U(dir / "textures")).written == 1);
}

static void TestABigPackIsReadQuickly() {
    const fs::path dir = Fresh("big");
    const fs::path mod = MakeMod(dir / "mod"), pack = dir / "textures" / "pack";
    AddPictures(pack, 64, 4);
    const std::vector<u8> tiny = {0x89, 'P', 'N', 'G'};
    for (int i = 0; i < 3000; ++i) {
        char name[64];
        std::snprintf(name, sizeof name, "tex1_16x16_%016X_4.png", 0x10000 + i);
        WriteFile(pack / ("f" + std::to_string(i % 30)) / name, tiny);
    }
    hfhd::Refresh(U(mod), U(dir / "textures"));
    const auto t0 = std::chrono::steady_clock::now();
    const hfhd::Outcome o = hfhd::Refresh(U(mod), U(dir / "textures"));  // (a start with nothing to write)
    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    std::printf("a start over a pack of %d files: %lld ms\n", 3064, ms);
    CHECK(o.kept == 1 && o.written == 0 && ms < 2000);
}

int main(int argc, char** argv) {
    g_work = argc > 1 ? fs::path(argv[1]) : fs::temp_directory_path() / "hf_hd_pictures_test";
    fs::create_directories(g_work);
    TestResizeIsTheInstallers();
    TestAPackGetsOurPictureAtItsScaleInTheOldNaming();
    TestAPackOfTheNewNamingStoredUpsideDownGetsItsNamesAndWay();
    TestABrokenPackJsonIsReadAsTheEmulatorsOldDefaults();
    TestABesidePictureNeedsThePacksPictureOfThatTextureAndTakesItsScale();
    TestThePacksOwnPictureOfOursWinsAndOurOldCopyGoes();
    TestAPackWithoutPicturesGetsNoneAndLosesOursButNotOtherFiles();
    TestTheInstallersCopiesStayAndOldOnesGo();
    TestACopyNewerThanTheMapStaysAndAnOlderOneIsMadeAgain();
    TestEachPackOfTheFolderGetsItsOwnAndARootPackItsFolder();
    TestNoMapOrAMapOfAnotherVersionLeavesThePacksAlone();
    TestAPictureThatIsNotAWholeMultipleIsLeftOut();
    TestNamesTheEmulatorIgnoresAreNoPictureOfThePack();
    TestAFolderThatCannotBeWrittenLeavesThePicturesOutAndThePackAsItIs();
    TestABigPackIsReadQuickly();
    std::printf("hf_hd_pictures_test: %s (%d failed)\n", failures ? "FAILED" : "ok", failures);
    return failures;
}
