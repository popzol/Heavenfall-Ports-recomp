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
// (QoL), Smithy View (Interface), the Cheats group's Fast Gathering, Interruptible Flex, Sharpening Cancel, Skip Quest End
// Timer, No Rewards Time Limit and Autotracker; the HUD size is the Heavenfall page's (Mods & Cheats, Heavenfall). The app's frame rate, bloom and 3D
// stay the app's (Heavenfall leaves its own rows out on Android).
//
// Pure data and two small functions: host-testable (tests/yield_test.cpp), no other header.
#pragma once

#include <atomic>
#include <cstring>
#include <string>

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
    {"gather_all", "off", "gather_all", "START, Mod Settings, Cheats, Fast Gathering",
     "START, Ajustes del mod, Trucos, Recolección rápida"},
    {"rewards_send_all", "off", "rewards_send_all", "START, Mod Settings, QoL, Hold A",
     "START, Ajustes del mod, QoL, Mantener A"},
    {"qol_flex_cancel", "off", "qol_flex_cancel", "START, Mod Settings, Cheats, Interruptible Flex",
     "START, Ajustes del mod, Trucos, Pose interrumpible"},
    {"qol_sharpen_cancel", "off", "qol_sharpen_cancel", "START, Mod Settings, Cheats, Sharpening Cancel",
     "START, Ajustes del mod, Trucos, Cancelar afilado"},
    {"qol_rewards_no_limit", "off", "qol_rewards_no_limit", "START, Mod Settings, Cheats, No Rewards Time Limit",
     "START, Ajustes del mod, Trucos, Premios sin límite"},
    {"skip_end", "off", "skip_end", "START, Mod Settings, Cheats, Skip Quest End Timer",
     "START, Ajustes del mod, Trucos, Saltar cuenta final"},
    {"fov", "1", "fov", "START, Mod Settings, Camera, Field of View", "START, Ajustes del mod, Cámara, Campo de visión"},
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

// The value the hooks take for `key`: the neutral one while the app yields, else the one given
inline std::string Apply(const std::string& key, const std::string& value) {
    if (!On()) return value;
    const Entry* e = Find(key.c_str());
    return e ? std::string(e->neutral) : value;
}

}  // namespace Port::Yield
// END heavenfall
