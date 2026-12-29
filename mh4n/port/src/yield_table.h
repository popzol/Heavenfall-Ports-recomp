// BEGIN heavenfall
// The app's settings that Heavenfall's own code mod also has: while Heavenfall's code mod is on, Heavenfall's setting wins
// and the app's one stops acting (the player: "Los ajustes de la app que tengan conflicto con los mios debe usar mis
// ajustes y no los de la app"). One table for both sides: the settings panel greys each row with where Heavenfall sets it,
// and the hooks take the neutral value in the row's place (hooks.cpp Set and SetOption, through Apply), so what the app
// does at run time is what the game does without it. The player's own values stay in mh4u.ini: without Heavenfall's mod
// they act again.
//
// Heavenfall's counterparts (checked in Heavenfall Beta's data: core/game/data/curated/mod_settings.json, the Beta
// manifest's code, docs/cheats/cheats.md): Damage Numbers (Interface > Damage Numbers), Field of View (Camera), Hold A
// (QoL), Smithy View (Interface), the Cheats group's Instant Gather, Send All to Box, Interruptible Flex, Sharpening
// Cancel, Skip Quest End Timer, No Rewards Time Limit and Autotracker; the HUD size is the Heavenfall page's (Mods & Cheats, Heavenfall). The app's frame rate, bloom and 3D
// stay the app's (Heavenfall leaves its own rows out on Android). 4u-native 1.0.2.6's Skip scenes with A, Eat and drink
// faster, Caravan quests in the Gathering Hall and Monster health (the page's five factors) are Heavenfall's own code's:
// Mod Settings' options 58, 59 and 57, and Heavenfall's difficulty engine for the health.
// The right stick is the player's Camera choice (Port's, the default, or Game's: the C-stick and Heavenfall's Better Camera),
// not a row of the table: TurnsPortCamera.
//
// Pure data and small functions (Apply, TurnsPortCamera): host-testable (tests/yield_test.cpp), no other header.
#pragma once

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace Port::Yield {

struct Entry {
    const char* key;      // mh4u.ini's key, what the hooks take (Set, SetOption)
    const char* neutral;  // the value that leaves the game as it is without the app's feature
    const char* row;      // the settings panel's row (its Row::key)
    const char* place_en;  // where Heavenfall sets it, after "Heavenfall sets this: "
    const char* place_es;
};

// A row that only means something with another one (the damage numbers' look, the held time of the quest's end): greyed
// with it
struct Follower {
    const char* row;
    const char* leader;  // an Entry's key
};

inline constexpr Entry kTable[] = {
    {"hud_size", "100", "hud_size", "Mods & Cheats, Heavenfall, HUD size", "Mods y trucos, Heavenfall, Tamaño del HUD"},
    {"damage_numbers", "off", "damage_numbers", "START, Mod Settings, Interface, Damage Numbers",
     "START, Ajustes del mod, Interfaz, Números de daño"},
    {"monsters_on_map", "off", "monsters_on_map", "START, Mod Settings, Cheats, Autotracker",
     "START, Ajustes del mod, Trucos, Autorrastreador"},
    {"weapon_tree", "off", "show_weapon_tree", "START, Mod Settings, Interface, Smithy View",
     "START, Ajustes del mod, Interfaz, Vista de forja"},
    {"qol_hold_gather", "off", "qol_hold_gather", "START, Mod Settings, QoL, Hold A",
     "START, Ajustes del mod, QoL, Mantener A"},
    // B369: Fast Gathering speeds each gather and Hold A repeats A; Heavenfall's own counterparts of these two are the
    // Cheats group's Instant Gather and Send All to Box
    {"gather_all", "off", "gather_all", "START, Mod Settings, Cheats, Instant Gather",
     "START, Ajustes del mod, Trucos, Recolección instantánea"},
    {"rewards_send_all", "off", "rewards_send_all", "START, Mod Settings, Cheats, Send All to Box",
     "START, Ajustes del mod, Trucos, Enviar todo a la caja"},
    {"qol_flex_cancel", "off", "qol_flex_cancel", "START, Mod Settings, Cheats, Interruptible Flex",
     "START, Ajustes del mod, Trucos, Pose interrumpible"},
    {"qol_sharpen_cancel", "off", "qol_sharpen_cancel", "START, Mod Settings, Cheats, Sharpening Cancel",
     "START, Ajustes del mod, Trucos, Cancelar afilado"},
    {"qol_rewards_no_limit", "off", "qol_rewards_no_limit", "START, Mod Settings, Cheats, No Rewards Time Limit",
     "START, Ajustes del mod, Trucos, Premios sin límite"},
    {"skip_end", "off", "skip_end", "START, Mod Settings, Cheats, Skip Quest End Timer",
     "START, Ajustes del mod, Trucos, Saltar cuenta final"},
    {"fov", "1", "fov", "START, Mod Settings, Camera, Field of View", "START, Ajustes del mod, Cámara, Campo de visión"},
    // 4u-native 1.0.2.6's features that Heavenfall's own code does (the user decided, 2026-12-07; Heavenfall's Mod Settings
    // options 57 Caravan quests in the Hall, 58 Scene skip, 59 Eat and drink faster, and Heavenfall's difficulty engine for
    // the monsters' health). Their rows are gone; the hooks take the neutral values, and online.cpp's health code and the
    // host's health message do not act (MonsterHealthActs, HostHealthMessages)
    {"event_skip", "off", "event_skip", "START, Mod Settings, QoL, Scene Skip",
     "START, Ajustes del mod, QoL, Saltar escenas"},
    {"eat_fast", "off", "eat_fast", "START, Mod Settings, Cheats, Eat and Drink Faster",
     "START, Ajustes del mod, Trucos, Comer y beber rápido"},
    {"village_in_hub", "off", "village_in_hub", "START, Mod Settings, Gameplay, Caravan in the Hall",
     "START, Ajustes del mod, Jugabilidad, Caravana en la sala"},
    {"monster_hp_1", "1.00", "monster_hp_1", "its difficulty engine (Heavenfall's monster health)",
     "su motor de dificultad (la vida de monstruos de Heavenfall)"},
    {"monster_hp_2", "1.00", "monster_hp_2", "its difficulty engine (Heavenfall's monster health)",
     "su motor de dificultad (la vida de monstruos de Heavenfall)"},
    {"monster_hp_3", "1.00", "monster_hp_3", "its difficulty engine (Heavenfall's monster health)",
     "su motor de dificultad (la vida de monstruos de Heavenfall)"},
    {"monster_hp_4", "1.00", "monster_hp_4", "its difficulty engine (Heavenfall's monster health)",
     "su motor de dificultad (la vida de monstruos de Heavenfall)"},
    {"monster_hp_village", "1.00", "monster_hp_village", "its difficulty engine (Heavenfall's monster health)",
     "su motor de dificultad (la vida de monstruos de Heavenfall)"},
};

inline constexpr Follower kFollowers[] = {
    {"DamageNumberSize", "damage_numbers"}, {"DamageNumberColour", "damage_numbers"},
    {"DamageNumberStyle", "damage_numbers"}, {"skip_end_hold", "skip_end"},
};

// Whether the app yields in this run: Heavenfall's code mod is on (set once at the game's start, before the options are
// read: android_main.cpp)
inline std::atomic<bool>& Flag() {
    static std::atomic<bool> on{false};
    return on;
}
inline void SetOn(bool on) { Flag().store(on); }
inline bool On() { return Flag().load(); }

inline const Entry* Find(const char* key) {
    for (const Entry& e : kTable)
        if (std::strcmp(e.key, key) == 0) return &e;
    return nullptr;
}
// The table's entry of a panel row (its key), a follower's leader's included; null for a row that does not yield
inline const Entry* FindRow(const char* row) {
    for (const Entry& e : kTable)
        if (std::strcmp(e.row, row) == 0) return &e;
    for (const Follower& f : kFollowers)
        if (std::strcmp(f.row, row) == 0) return Find(f.leader);
    return nullptr;
}

// B234: the app's own features that have no place with Heavenfall's code mod (not settings Heavenfall also has: they go,
// with their rows). The Town actions: Heavenfall's single-screen mode draws the Guild Card and Hunters for Hire on the top
// screen, which the actions' enlarged touch screen covered, and START's rows open Hunters for Hire as a menu; the touch
// screen's corner (its button) still reaches Gestures, Friends and the Guild Card. Move the HUD for touch (4u-native
// 1.0.2.5, [Controls] MoveHUD): it moves the game's map left of the right thumb's buttons on a wide screen, from the place
// the game puts it; Heavenfall's HUD Layout places the minimap (as the HUD editor's map part, B218), so the row goes and the
// runtime's hud_touch is never sent on
inline constexpr const char* kGoneRows[] = {"TownMenu", "MoveHUD"};
inline bool Gone(const char* row) {
    for (const char* g : kGoneRows)
        if (std::strcmp(g, row) == 0) return true;
    return false;
}
inline bool TownActions(bool yield_on) { return !yield_on; }
// The app's Smithy weapon tree (its touch button and the right stick's click in the Smithy): Heavenfall's own Smithy View
// (Interface > Smithy View) takes its place, and the app's tree is off with the mod (the table's weapon_tree row)
inline bool PortWeaponTree(bool yield_on) { return !yield_on; }
// Whether the PC's controls list (F2) shows the keys of a feature: one that yields to Heavenfall (the Town actions' keys
// and SELECT's list of them, the app's weapon tree) is left out while the mod is on, as it does nothing then; the rest
// stays. `feature`: "town_actions", "weapon_tree" or any other
inline bool ControlsListHas(const char* feature, bool yield_on) {
    if (std::strcmp(feature, "town_actions") == 0) return TownActions(yield_on);
    if (std::strcmp(feature, "weapon_tree") == 0) return PortWeaponTree(yield_on);
    return true;
}
inline bool MoveHud(bool yield_on, bool setting) { return !yield_on && setting; }

// B236: with Heavenfall's single-screen mode Select is the kick in a quest (Heavenfall's select_kick, with the game's
// Options > START at Menu, its default), and the app's touch controls had no kick: the hunt's SELECT is shown by default
// there and wears the kick's icon while it kicks. `kick_row`: the place of Mod Settings' row Kick (SELECT) for the
// character in play (1 on, 0 off, -1 none read: on, its default); `start_option`: the game's START option (0 Menu, 1 Kick,
// -1 not read: Menu). The two-screen variant keeps Select as a second START and shows the game's own kick button
inline bool SelectShownByDefault(bool yield_on, bool one_screen) { return yield_on && one_screen; }
inline bool SelectKicks(bool heavenfall_one_screen, bool in_quest, bool menu, int kick_row, int start_option) {
    return heavenfall_one_screen && in_quest && !menu && kick_row != 0 && start_option != 1;
}

// 4u-native 1.0.2.6's Monster health (online.cpp: the difficulty table's health floats scaled for a quest by its hunters,
// and the hall host's values sent to its guests): Heavenfall's own difficulty engine sets the monsters' health, so with
// Heavenfall's code mod the app never writes the table and the host never sends its message
inline bool MonsterHealthActs(bool yield_on) { return !yield_on; }
inline bool HostHealthMessages(bool yield_on) { return !yield_on; }

// The one of the app's two old eating cheats (up to 1.0.2.5) that was on, carried over as the row Eat and drink faster
// ("on", "faster", "" none): with Heavenfall's code mod (its own Eat and Drink Faster) nothing is carried over
inline std::string EatFastCarried(bool yield_on, const std::string& value) { return yield_on ? std::string() : value; }

// The value the hooks take for `key`: the neutral one while the app yields, else the one given
inline std::string Apply(const std::string& key, const std::string& value) {
    if (!On()) return value;
    const Entry* e = Find(key.c_str());
    return e ? std::string(e->neutral) : value;
}

// What turns the camera: the port's own turn (cam_yaw and cam_pitch, taken by the game's camera hook) or the game's C-stick.
// B187 (app 1.1.0) made every source the C-stick with Heavenfall's code mod on, for the Radial Menu, Better Camera and
// Camera Speed, which read only the C-stick; a player's report on 1.1.1 found the port's turn snappier than Better Camera's
// glide, and the user chose (2026-12-04) the port's turn back as the default of a Camera choice, Port's or Game's (the
// stick's row, mh4u-app.ini's [Controls] RightStick: camera or cstick). With Heavenfall on and Port's chosen, the stick
// reaches the game as the C-stick only while it must point at something there: L held while the Radial Menu is on for
// the character in play, or a menu of the game's open (Edit Slots, whose cursor is the C-stick; StickToGameNow). Stick:
// the right stick and the camera keys; Drag: the mouse, the touch drag and the gyro, which without Heavenfall turn the
// port's camera whatever the stick's row says (upstream's).
enum class Source { Stick, Drag };
inline bool TurnsPortCamera(Source source, bool hook_active, bool setting_cstick, bool yield_on, bool stick_to_game) {
    if (!hook_active) return false;
    if (yield_on && (setting_cstick || stick_to_game)) return false;
    return source == Source::Drag || !setting_cstick;
}
// Whether the stick reaches the game now (with Heavenfall on and the port's camera): a menu of the game's open (Edit
// Slots, whose cursor is the C-stick), or L held while Heavenfall's Radial Menu is on for the character in play
// (`wheel_enabled`: 1 on, 0 off, -1 none read — an older set without a rows file: treated as on so the wheel stays
// aimable)
inline bool StickToGameNow(bool game_menu, bool l_held, int wheel_enabled) {
    return game_menu || (l_held && wheel_enabled != 0);
}
// The last frame's answer (android_main.cpp sets it as it sends the game its input; the controls and the touch read it)
inline std::atomic<bool>& StickToGameFlag() {
    static std::atomic<bool> now{false};
    return now;
}
inline void SetStickToGame(bool now) { StickToGameFlag().store(now, std::memory_order_relaxed); }
inline bool StickToGame() { return StickToGameFlag().load(std::memory_order_relaxed); }

// B187: the game reads the C-stick only through its extra pad (the Circle Pad Pro, which a New 3DS's C-stick also uses), which
// it starts only while its Circle Pad Pro option (off by default) is on: the answer of sGameControl's button-layout read
// (0x2B0174: the option's layout 0..3, or 0xFF with the option off) is 0xFF with it off. With Heavenfall on, 0xFF becomes the
// default layout (ZL and ZR as L and R) so the C-stick arrives whatever the option says; a layout the player chose stays.
inline constexpr unsigned kExtraPadOff = 0xFF;
inline constexpr unsigned kExtraPadDefaultLayout = 0;
inline bool ExtraPadForced(unsigned answer, bool yield_on) { return yield_on && answer == kExtraPadOff; }
inline unsigned ExtraPadConfig(unsigned answer, bool yield_on) {
    return ExtraPadForced(answer, yield_on) ? kExtraPadDefaultLayout : answer;
}
// With the extra pad forced ZL stays the app's own (its target button) while the hunter is played: the game would take it as
// L there, which a player with the option off never had. While a menu or a window of the game's has the buttons (GameState
// menu 1) ZL reaches the game, as on a New 3DS: Heavenfall's Layered Gear toggles its owned plate with it. ZR always
// reaches the game (the default layout's R; with L held, Heavenfall's item wheel's trigger ZR): the app has no kick of its
// own (Heavenfall's kick is SELECT, by the game's option START), and its Skip on ZR once a quest is complete still sees it
// (SetHostTriggers). A real extra pad (the option on) passes both.
enum class Trigger { ZL, ZR };
inline bool TriggerToGame(Trigger trigger, bool pressed, bool extra_pad_forced, bool game_menu) {
    return pressed && (trigger == Trigger::ZR || !extra_pad_forced || game_menu);
}

// The app works only with Heavenfall: the panel has none of the table's rows (settings_yield.inc), and each start writes
// the keys Heavenfall sets into the app's mh4u.ini at their neutral values (first_run_fill), so a value a player had set
// before stays off. Beyond the table's keys: the HUD map part's move and size (Heavenfall's HUD Layout places the minimap;
// the app's editor no longer offers that part; its hidden flag, the touch controls' Map button's, stays) and the supply
// box's wait (the app no longer cuts it: Heavenfall's No Supply Box Delay decides). The app's old kick key goes
// (Heavenfall's kick is SELECT). The right stick is mh4u-app.ini's, not here.
struct IniValue {
    const char* key;
    const char* value;
};
inline constexpr IniValue kIniExtra[] = {{"hud_map", "0 0"}, {"supply_box_wait", "on"}};
inline constexpr const char* kIniDropped[] = {"kick"};

// A line's key (before '='), "" for a comment, a blank line or a line without '='
inline std::string IniKey(const std::string& line) {
    const size_t a = line.find_first_not_of(" \t");
    if (a == std::string::npos || line[a] == '#') return "";
    const size_t eq = line.find('=');
    if (eq == std::string::npos || eq < a) return "";
    std::string k = line.substr(a, eq - a);
    while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
    return k;
}

// `lines` (an mh4u.ini) with every key Heavenfall sets at its neutral value (added at the end when missing) and the dropped
// keys taken out; `*changed` says whether anything differs
inline std::vector<std::string> NeutralIni(const std::vector<std::string>& lines, bool* changed) {
    std::vector<std::pair<std::string, std::string>> wanted;
    for (const Entry& e : kTable) wanted.emplace_back(e.key, e.neutral);
    for (const IniValue& v : kIniExtra) wanted.emplace_back(v.key, v.value);
    std::vector<std::string> out;
    std::vector<bool> seen(wanted.size(), false);
    bool differs = false;
    for (const std::string& line : lines) {
        const std::string key = IniKey(line);
        bool dropped = false;
        for (const char* d : kIniDropped) dropped = dropped || key == d;
        if (dropped) {
            differs = true;
            continue;
        }
        size_t w = 0;
        while (w < wanted.size() && wanted[w].first != key) w++;
        if (key.empty() || w == wanted.size()) {
            out.push_back(line);
            continue;
        }
        std::string neutral = wanted[w].first + " = " + wanted[w].second;
        if (key == "hud_map") {  // (its fourth number, hidden, is the touch controls' Map button's: kept)
            float dx = 0, dy = 0, k = 1;
            int hide = 0;
            const std::string value = line.substr(line.find('=') + 1);
            if (std::sscanf(value.c_str(), "%f %f %f %d", &dx, &dy, &k, &hide) == 4 && hide != 0) neutral = "hud_map = 0 0 1 1";
        }
        if (seen[w]) {  // (a second line of the same key: the first one counts)
            differs = true;
            continue;
        }
        seen[w] = true;
        differs = differs || line != neutral;
        out.push_back(neutral);
    }
    for (size_t w = 0; w < wanted.size(); w++) {
        if (seen[w]) continue;
        out.push_back(wanted[w].first + " = " + wanted[w].second);
        differs = true;
    }
    *changed = differs;
    return out;
}

// The sharper picture of Heavenfall Beta's own defaults (its emulator build starts with the glow, the far blur and the 3D
// dither pattern off: gui_defaults.json cheat_no_bloom_dof and cheat_3d_mode): on the PC with Heavenfall's code mod, the
// keys the player never set start off. The player's own rows stay the port's (Graphics, Picture and sound): a key that is
// in the file, on or off, is never touched, so a saved choice survives every start. The dither is off at 1x too (the port's
// own default is on at 1x, off above it). Not Android's (its defaults are the phone's: first_run.cpp).
inline constexpr IniValue kIniSharp[] = {{"bloom", "off"}, {"depth_of_field", "off"}, {"dither", "off"}};

// `lines` (an mh4u.ini) with the keys of kIniSharp the file lacks added at the end, off; `yield_on` false: untouched.
// `*changed` says whether a line was added
inline std::vector<std::string> SharpIni(const std::vector<std::string>& lines, bool yield_on, bool* changed) {
    std::vector<std::string> out = lines;
    bool added = false;
    if (yield_on) {
        for (const IniValue& v : kIniSharp) {
            bool has = false;
            for (const std::string& line : lines) has = has || IniKey(line) == v.key;
            if (has) continue;
            out.push_back(std::string(v.key) + " = " + v.value);
            added = true;
        }
    }
    *changed = added;
    return out;
}

}  // namespace Port::Yield
// END heavenfall
