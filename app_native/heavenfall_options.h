// Heavenfall's own options (the settings panel's Heavenfall page): the file they are kept in and the rules on them, plain C++17
// with no SDL or Android so a host test builds it (tests/heavenfall_options_test.cpp). The Java side reads the same file
// (io.github.popzol.heavenfall.HeavenfallOptions: Home's variant choice, the flag files) and the two must agree on the keys
// and on how a variant is named (Variants.java); a JVM test reads this header and fails when they differ.
//
//   <files>/heavenfall_options.json:
//   {"format":1,"single_screen":true,"hud_size":100,"layered_gear":true,"jukebox":true,"cheats":false}
//
// Single Screen Mode and the HUD size are in the mod itself: they need another version of it (a variant of the set,
// applied by Home). Layered Gear, the Jukebox and Cheats are read by the game at its start from two small files in its extra
// data that the Java side writes from this file (HeavenfallFlags.java).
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
inline constexpr int kHudSizes[] = {100, 90, 80, 70, 60};
inline constexpr int kHudCount = 5;
// the variant a mod needs when Single Screen is off (HUD 100 there), and the prefix of a HUD size's
inline constexpr const char* kTwoScreens = "TwoScreens";
inline constexpr const char* kHudPrefix = "HUD";

struct Options {
    bool single_screen = true;
    int hud_size = kHudDefault;  // kept while Single Screen is off: it has no effect then
    bool layered_gear = true, jukebox = true, cheats = false;
    bool operator==(const Options& o) const {
        return single_screen == o.single_screen && hud_size == o.hud_size && layered_gear == o.layered_gear &&
               jukebox == o.jukebox && cheats == o.cheats;
    }
    bool operator!=(const Options& o) const { return !(*this == o); }
};

inline bool valid_hud(int percent) {
    for (int size : kHudSizes)
        if (size == percent) return true;
    return false;
}

// The variant of the mod these options need: "" (the default set), "HUD90".."HUD60" or "TwoScreens"
inline std::string variant(const Options& o) {
    if (!o.single_screen) return kTwoScreens;
    return o.hud_size == kHudDefault ? std::string() : kHudPrefix + std::to_string(o.hud_size);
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
inline std::string options_path() { return files_dir() + "/" + kFile; }
inline std::string installed_path() { return files_dir() + "/heavenfall/installed.json"; }

inline std::string to_json(const Options& o) {
    char text[200];
    std::snprintf(text, sizeof text, "{\"format\":%d,\"single_screen\":%s,\"hud_size\":%d,\"layered_gear\":%s,\"jukebox\":%s,\"cheats\":%s}",
                  kFormat, o.single_screen ? "true" : "false", o.hud_size, o.layered_gear ? "true" : "false",
                  o.jukebox ? "true" : "false", o.cheats ? "true" : "false");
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
