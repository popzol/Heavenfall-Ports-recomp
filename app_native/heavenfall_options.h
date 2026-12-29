// Heavenfall's own options (the settings panel's Heavenfall page): the file they are kept in and the rules on them, plain C++17
// with no SDL or Android so a host test builds it (tests/heavenfall_options_test.cpp). The Java side reads the same file
// (io.github.popzol.heavenfall.HeavenfallOptions: Home's variant choice, the flag files) and the two must agree on the keys
// and on how a variant is named (Variants.java); a JVM test reads this header and fails when they differ.
//
//   <files>/heavenfall_options.json:
//   {"format":1,"single_screen":true,"hud_size":100,"layered_gear":true,"jukebox":true,"cheats":false,
//    "layered_by_rank":true,"rare_exchange":true,"jukebox_xx":true,"skip_intro":false,"quality_of_life":true,
//    "scene_skip":true}
//
// Single Screen Mode and the HUD size are in the mod itself: they need another version of it (a variant of the set,
// applied by Home). The others (Layered Gear, its unlocking by rank, the Rare Materials Exchange, the Jukebox, MH XX's songs,
// skipping the prologue, the quality-of-life options, skipping scenes, Cheats) are read by the game at its start from two small files in its
// extra data that the Java side writes from this file (HeavenfallFlags.java). Each starts as Heavenfall Beta's installer has
// it; the game turns off what depends on a switch that is off (needs(), which the page greys).
#pragma once

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace hfopt {

inline constexpr const char* kFile = "heavenfall_options.json";
inline constexpr int kFormat = 1;
inline constexpr int kHudDefault = 100;
inline constexpr int kHudSizes[] = {100, 90, 80, 70, 60, 50};
inline constexpr int kHudCount = 6;
// the variant a mod needs when Single Screen is off (HUD 100 there), and the prefix of a HUD size's
inline constexpr const char* kTwoScreens = "TwoScreens";
inline constexpr const char* kHudPrefix = "HUD";

struct Options {
    bool single_screen = true;
    int hud_size = kHudDefault;  // kept while Single Screen is off: it has no effect then
    bool layered_gear = true, jukebox = true, cheats = false;
    bool layered_by_rank = true, rare_exchange = true, jukebox_xx = true, skip_intro = false, quality_of_life = true;
    // Scene skip (Mod Settings option 58, off-bit 0x80): on. (The Caravan quests in the Hall are gone from this page: the
    // game's Seamless Co-op row has them, off-bit 0x40 is reserved and a file that names "caravan_in_hall" is read as
    // if it did not)
    bool scene_skip = true;
    // the options the game reads at its start (all but Single Screen and the HUD size) are the same
    bool same_run_time(const Options& o) const {
        return layered_gear == o.layered_gear && jukebox == o.jukebox && cheats == o.cheats &&
               layered_by_rank == o.layered_by_rank && rare_exchange == o.rare_exchange && jukebox_xx == o.jukebox_xx &&
               skip_intro == o.skip_intro && quality_of_life == o.quality_of_life &&
               scene_skip == o.scene_skip;
    }
    bool operator==(const Options& o) const {
        return single_screen == o.single_screen && hud_size == o.hud_size && same_run_time(o);
    }
    bool operator!=(const Options& o) const { return !(*this == o); }
};

// A change of the options the game reads at its start: it applies when the game starts again
inline bool run_time_differs(const Options& a, const Options& b) { return !a.same_run_time(b); }

// What a run-time switch waits on: nothing when it acts, else the switch (or the mod's set) that turns it off in the game
// (docs/install/android_app.md in Heavenfall, "What depends on what"). The page greys a row that waits on something.
enum class Needs { nothing, layered_gear, quality_of_life, jukebox, xx_set };
inline Needs layered_by_rank_needs(const Options& o) { return o.layered_gear ? Needs::nothing : Needs::layered_gear; }
inline Needs rare_exchange_needs(const Options& o) { return o.layered_gear ? Needs::nothing : Needs::layered_gear; }
inline Needs jukebox_needs(const Options& o) { return o.quality_of_life ? Needs::nothing : Needs::quality_of_life; }
inline Needs skip_intro_needs(const Options& o) { return o.quality_of_life ? Needs::nothing : Needs::quality_of_life; }
// MH XX's songs: only a set made with MH XX has them (installed.json's "xx")
inline Needs jukebox_xx_needs(const Options& o, bool xx_set) {
    if (!xx_set) return Needs::xx_set;
    if (!o.quality_of_life) return Needs::quality_of_life;
    return o.jukebox ? Needs::nothing : Needs::jukebox;
}

inline bool valid_hud(int percent) {
    for (int size : kHudSizes)
        if (size == percent) return true;
    return false;
}

// The variant of the mod these options need: "" (the default set), "HUD90".."HUD50" or "TwoScreens"
inline std::string variant(const Options& o) {
    if (!o.single_screen) return kTwoScreens;
    return o.hud_size == kHudDefault ? std::string() : kHudPrefix + std::to_string(o.hud_size);
}

// The HUD size (percent) the mod of a variant draws its HUD at: a HUD size's variant's, else 100 (the default set and
// TwoScreens: the game's own). The hooks' item bar touch zone takes it from the game's start (Port::Hooks::SetModHudSize)
inline int variant_hud_size(const std::string& variant_name) {
    const std::string prefix = kHudPrefix;
    if (variant_name.compare(0, prefix.size(), prefix) != 0) return kHudDefault;
    const std::string digits = variant_name.substr(prefix.size());
    if (digits.empty() || digits.size() > 3 || digits.find_first_not_of("0123456789") != std::string::npos) return kHudDefault;
    const int percent = std::stoi(digits);
    return valid_hud(percent) ? percent : kHudDefault;
}

// What installed.json says its set's variant is ("" when it has none: the default's); installed.json is the Java side's record
inline std::string installed_variant(const std::string& installed_json) {
    const std::string key = "\"variant\"";
    size_t at = installed_json.find(key);
    if (at == std::string::npos) return "";
    at = installed_json.find(':', at + key.size());
    if (at == std::string::npos) return "";
    at = installed_json.find('"', at);
    if (at == std::string::npos) return "";
    const size_t end = installed_json.find('"', at + 1);
    if (end == std::string::npos) return "";
    std::string name = installed_json.substr(at + 1, end - at - 1);
    for (char c : name)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) return "";
    return name;
}

// Whether installed.json says `name`: true ("xx", "mh4g": what its set was made with; Installed.java)
inline bool installed_flag(const std::string& installed_json, const char* name) {
    const std::string key = std::string("\"") + name + "\"";
    size_t at = installed_json.find(key);
    if (at == std::string::npos) return false;
    at = installed_json.find(':', at + key.size());
    if (at == std::string::npos) return false;
    at = installed_json.find_first_not_of(" \t\r\n", at + 1);
    return at != std::string::npos && installed_json.compare(at, 4, "true") == 0;
}

// The mod installed is of another variant than the options need: the page says so, and Home offers to apply them
inline bool needs_other_version(const Options& o, const std::string& installed_variant_name) { return variant(o) != installed_variant_name; }

// Whether the game's touch-screen menus are drawn on the top screen by a code mod: another code mod's (jM5557's single
// screen mod) always, Heavenfall's own unless its installed variant is TwoScreens (Single Screen off: the menus stay on the
// touch screen and the touch screen is shown). The app's own single-screen mode stays off with any code mod.
inline bool menus_on_top(bool other_code_mod, bool heavenfall_code_mod, const std::string& installed_variant_name) {
    return other_code_mod || (heavenfall_code_mod && installed_variant_name != kTwoScreens);
}

// The app's files folder (SDL's internal storage path): where the options file is, and installed.json in its heavenfall/
// folder. Set once by android_main.cpp.
inline std::string& files_dir() {
    static std::string dir;
    return dir;
}
// The folder installed.json is in: "" its files folder's heavenfall/ (Android's); the PC's is the options file's own
// folder, <home>/heavenfall (pc_home.h), set once by pc_main.cpp
inline std::string& installed_dir() {
    static std::string dir;
    return dir;
}
inline std::string options_path() { return files_dir() + "/" + kFile; }
inline std::string installed_path() {
    return (installed_dir().empty() ? files_dir() + "/heavenfall" : installed_dir()) + "/installed.json";
}

inline const char* json_bool(bool on) { return on ? "true" : "false"; }

inline std::string to_json(const Options& o) {
    char text[480];
    std::snprintf(text, sizeof text,
                  "{\"format\":%d,\"single_screen\":%s,\"hud_size\":%d,\"layered_gear\":%s,\"jukebox\":%s,\"cheats\":%s,"
                  "\"layered_by_rank\":%s,\"rare_exchange\":%s,\"jukebox_xx\":%s,\"skip_intro\":%s,\"quality_of_life\":%s,"
                  "\"scene_skip\":%s}",
                  kFormat, json_bool(o.single_screen), o.hud_size, json_bool(o.layered_gear), json_bool(o.jukebox),
                  json_bool(o.cheats), json_bool(o.layered_by_rank), json_bool(o.rare_exchange), json_bool(o.jukebox_xx),
                  json_bool(o.skip_intro), json_bool(o.quality_of_life),
                  json_bool(o.scene_skip));
    return text;
}

// The text after "key": (spaces skipped), or "" when the key is not there
inline std::string value_of(const std::string& json, const char* key) {
    const std::string quoted = std::string("\"") + key + "\"";
    size_t at = json.find(quoted);
    if (at == std::string::npos) return "";
    at = json.find(':', at + quoted.size());
    if (at == std::string::npos) return "";
    at++;
    while (at < json.size() && (json[at] == ' ' || json[at] == '\t' || json[at] == '\n' || json[at] == '\r')) at++;
    size_t end = at;
    while (end < json.size() && json[end] != ',' && json[end] != '}' && json[end] != ' ' && json[end] != '\n' && json[end] != '\r') end++;
    return json.substr(at, end - at);
}

// The options in `json`: the defaults for a text that is none and for each key it lacks or has wrong
inline Options parse(const std::string& json) {
    Options o;
    if (json.find('{') == std::string::npos) return o;
    auto flag = [&](const char* key, bool& into) {
        const std::string v = value_of(json, key);
        if (v == "true") into = true;
        else if (v == "false") into = false;
    };
    flag("single_screen", o.single_screen);
    flag("layered_gear", o.layered_gear);
    flag("jukebox", o.jukebox);
    flag("cheats", o.cheats);
    flag("layered_by_rank", o.layered_by_rank);
    flag("rare_exchange", o.rare_exchange);
    flag("jukebox_xx", o.jukebox_xx);
    flag("skip_intro", o.skip_intro);
    flag("quality_of_life", o.quality_of_life);
    flag("scene_skip", o.scene_skip);
    const std::string hud = value_of(json, "hud_size");
    if (!hud.empty()) {
        char* end = nullptr;
        const long n = std::strtol(hud.c_str(), &end, 10);
        if (end && *end == 0 && valid_hud((int)n)) o.hud_size = (int)n;
    }
    return o;
}

inline bool read_text(const std::string& path, std::string* out) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[4096];
    size_t n;
    out->clear();
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0 && out->size() < (1u << 20)) out->append(buf, n);
    std::fclose(f);
    return true;
}

// The options file's, the defaults when it is not there
inline Options read(const std::string& path) {
    std::string text;
    return read_text(path, &text) ? parse(text) : Options();
}

// The variant installed.json records now ("" without the file: the default's)
inline std::string installed_variant_now() {
    std::string text;
    return read_text(installed_path(), &text) ? installed_variant(text) : std::string();
}

// Made with MH XX, the only sets with MH XX's songs; with MH4G's exclusives
inline bool installed_xx(const std::string& installed_json) { return installed_flag(installed_json, "xx"); }
inline bool installed_mh4g(const std::string& installed_json) { return installed_flag(installed_json, "mh4g"); }

// Whether the set installed now was made with MH XX (false without installed.json)
inline bool installed_xx_now() {
    std::string text;
    return read_text(installed_path(), &text) && installed_xx(text);
}
inline bool installed_mh4g_now() {
    std::string text;
    return read_text(installed_path(), &text) && installed_mh4g(text);
}

// Written whole or not at all: a temporary file, fsync, rename over the old one
inline bool write(const std::string& path, const Options& o) {
    const std::string temp = path + ".tmp";
    const std::string text = to_json(o);
    std::FILE* f = std::fopen(temp.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size() && std::fflush(f) == 0;
#ifdef _WIN32
    ok = ok && _commit(_fileno(f)) == 0;
#else
    ok = ok && fsync(fileno(f)) == 0;
#endif
    ok = (std::fclose(f) == 0) && ok;
#ifdef _WIN32
    if (ok) std::remove(path.c_str());  // (Windows' rename does not replace)
#endif
    if (ok) ok = std::rename(temp.c_str(), path.c_str()) == 0;
    if (!ok) std::remove(temp.c_str());
    return ok;
}

}  // namespace hfopt
