// The app's settings that yield to Heavenfall's code mod (src/yield_table.h), on the host: `yield_test` prints PASS or
// FAIL for each test and exits with the number that failed (run_yield_test.sh). The table against the settings panel's
// and the hooks' keys is checked by the app's JVM test (YieldTest).
#include "../src/yield_table.h"

#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace Y = Port::Yield;

namespace {

int failed = 0;

void report(const char* name, bool ok) {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    failed += ok ? 0 : 1;
}

// Without Heavenfall's mod every value goes through as the player set it: the app's features act (the break: a table that
// changed the values for everyone would take the features away from a player without Heavenfall)
void passes_through_without_the_mod() {
    Y::SetOn(false);
    bool ok = true;
    for (const Y::Entry& e : Y::kTable) ok = ok && Y::Apply(e.key, "on") == "on" && Y::Apply(e.key, "80") == "80";
    report("without Heavenfall's mod every value is the player's", ok);
}

// With it, each yielded key takes its neutral value, whatever the player set; any other key is untouched (the break: the
// frame rate, bloom or the health bars stopping too)
void takes_the_neutral_value_with_the_mod() {
    Y::SetOn(true);
    bool ok = true;
    for (const Y::Entry& e : Y::kTable) ok = ok && Y::Apply(e.key, "on") == e.neutral && Y::Apply(e.key, "60") == e.neutral;
    report("with Heavenfall's mod each yielded key takes its neutral value", ok);
    bool kept = Y::Apply("fps", "60") == "60" && Y::Apply("bloom", "on") == "on" && Y::Apply("stereo_3d", "on") == "on" &&
                Y::Apply("monster_health_bar", "on") == "on" && Y::Apply("quick_items", "on") == "on" &&
                Y::Apply("bow_aim", "on") == "on" && Y::Apply("", "x") == "x";
    report("with it the app's frame rate, bloom, 3D, health bars and quick items stay", kept);
    Y::SetOn(false);
}

// The table's shape: a key once, a row once, every text there, a neutral value that means off or the game's own size
void table_is_well_formed() {
    std::set<std::string> keys, rows;
    bool ok = true;
    for (const Y::Entry& e : Y::kTable) {
        ok = ok && keys.insert(e.key).second && rows.insert(e.row).second;
        ok = ok && *e.key && *e.neutral && *e.row && *e.place_en && *e.place_es;
        ok = ok && (!std::strcmp(e.neutral, "off") || !std::strcmp(e.neutral, "100") || !std::strcmp(e.neutral, "1") ||
                    !std::strcmp(e.neutral, "cstick"));
        ok = ok && std::strcmp(e.place_en, e.place_es) != 0;  // (a place named in both languages)
    }
    report("the table lists each key and row once, with its neutral value and its place in both languages", ok);
    report("the table has the twelve rows the player named and the right stick", sizeof Y::kTable / sizeof Y::kTable[0] == 13);
}

// B187: the right stick's row yields with its three followers (the camera's speed and its two inverts), which mean
// something only while the port turns the camera; the place is the Better Camera page of Heavenfall's Mod Settings
void right_stick_row_yields_with_its_followers() {
    const Y::Entry* e = Y::Find("RightStick");
    report("the right stick is a row of the table that takes the C-stick", e && !std::strcmp(e->neutral, "cstick") &&
                                                                              !std::strcmp(e->row, "RightStick"));
    report("its place names Heavenfall's Better Camera in both languages",
           e && std::strstr(e->place_en, "Camera, Better Camera") && std::strstr(e->place_es, "Cámara, Cámara mejorada"));
    bool ok = true;
    for (const char* row : {"StickSpeed", "InvertX", "InvertY"}) ok = ok && Y::FindRow(row) == e && e != nullptr;
    report("the stick's speed and its two inverts follow it", ok);
    Y::SetOn(true);
    report("with Heavenfall the setting reads as the C-stick whatever the player set",
           Y::Apply("RightStick", "camera") == "cstick");
    Y::SetOn(false);
    report("without it the setting is the player's", Y::Apply("RightStick", "camera") == "camera");
}

// B187: where the right stick, the keys, the mouse, the touch drag and the gyro go. The port's camera turn only while the
// game's camera hook runs, the player chose Camera for the stick and Heavenfall is off; with Heavenfall on all of them
// are the game's C-stick (the Radial Menu, Better Camera and Camera Speed read only that)
void routing_of_the_camera_turn() {
    using Y::Source;
    auto camera = [](Source s, bool hook, bool cstick, bool yield) { return Y::TurnsPortCamera(s, hook, cstick, yield); };
    report("stick on Camera, hook running, no Heavenfall: the port's camera", camera(Source::Stick, true, false, false));
    report("stick on Camera, hook running, Heavenfall on: the C-stick (the break: the Radial Menu could not be aimed)",
           !camera(Source::Stick, true, false, true));
    report("stick on C-stick: never the port's camera", !camera(Source::Stick, true, true, false));
    report("no hook (a menu, a town): the C-stick", !camera(Source::Stick, false, false, false));
    report("the mouse and the touch drag turn the camera without Heavenfall, whatever the stick's setting",
           camera(Source::Drag, true, false, false) && camera(Source::Drag, true, true, false));
    report("the mouse, the drag and the gyro go as the C-stick with Heavenfall",
           !camera(Source::Drag, true, false, true) && !camera(Source::Drag, true, true, true));
    report("the drag without the hook is the C-stick", !camera(Source::Drag, false, false, false));
    // every combination: with Heavenfall on, the port's camera never turns
    bool never = true;
    for (int bits = 0; bits < 8; bits++)
        for (Source s : {Source::Stick, Source::Drag}) never = never && !camera(s, bits & 1, bits & 2, true);
    report("with Heavenfall on nothing turns the port's camera", never);
}

void followers_follow_a_listed_leader() {
    bool ok = true;
    for (const Y::Follower& f : Y::kFollowers) ok = ok && Y::Find(f.leader) != nullptr && Y::FindRow(f.row) == Y::Find(f.leader);
    report("each follower row has a listed leader", ok);
    report("a row of the table finds its entry, an unknown row none",
           Y::FindRow("hud_size") == Y::Find("hud_size") && Y::FindRow("show_weapon_tree") == Y::Find("weapon_tree") &&
               Y::FindRow("fps") == nullptr && Y::FindRow("LockOn") == nullptr);
}

// B187, the game's own Circle Pad Pro option (settings + 0x7D; off by default): the game starts its extra pad, the only way
// the C-stick reaches it, only when its answer to "which button layout" (0x2B0174) is not 0xFF. With Heavenfall on the answer
// 0xFF becomes layout 0 (ZL and ZR as L and R) so the C-stick always arrives; any other answer is the player's own
void extra_pad_is_always_on_with_heavenfall() {
    report("the game's option off (0xFF) with Heavenfall: the default layout, so the game starts its extra pad",
           Y::ExtraPadConfig(0xFF, true) == 0 && Y::ExtraPadForced(0xFF, true));
    report("the game's option on keeps the player's layout, whatever Heavenfall says",
           Y::ExtraPadConfig(0, true) == 0 && Y::ExtraPadConfig(1, true) == 1 && Y::ExtraPadConfig(2, true) == 2 &&
               Y::ExtraPadConfig(3, true) == 3 && !Y::ExtraPadForced(2, true));
    report("without Heavenfall the answer is the game's, the option off included (the break: a player without the mod "
           "would get an extra pad)",
           Y::ExtraPadConfig(0xFF, false) == 0xFF && Y::ExtraPadConfig(1, false) == 1 && !Y::ExtraPadForced(0xFF, false));
    // ZL: with the extra pad forced it stays the app's own (the target button) while the hunter is played; the game would
    // take it as L there, which nobody asked for with its option off. In a menu or a window of the game's it reaches the
    // game (Heavenfall's Layered Gear toggles its owned plate with ZL). ZR always reaches the game, as on a New 3DS: the app
    // has no kick of its own any more, and Heavenfall's item wheel takes L + ZR (its trigger ZR)
    report("a forced extra pad keeps ZL out of the game while the hunter is played, a real one passes it",
           !Y::TriggerToGame(Y::Trigger::ZL, true, true, false) && Y::TriggerToGame(Y::Trigger::ZL, true, false, false) &&
               !Y::TriggerToGame(Y::Trigger::ZL, false, false, false));
    report("ZL reaches the game in the game's menus with the extra pad forced (the break: Layered Gear's owned plate never "
           "took ZL on Android)",
           Y::TriggerToGame(Y::Trigger::ZL, true, true, true) && !Y::TriggerToGame(Y::Trigger::ZL, false, true, true));
    report("ZR reaches the game with the extra pad forced or not (the wheel's trigger ZR; the break: L + ZR did nothing)",
           Y::TriggerToGame(Y::Trigger::ZR, true, true, false) && Y::TriggerToGame(Y::Trigger::ZR, true, false, false) &&
               Y::TriggerToGame(Y::Trigger::ZR, true, true, true) && !Y::TriggerToGame(Y::Trigger::ZR, false, true, false));
}

// The app works only with Heavenfall: its rows that Heavenfall sets are gone from the panel, and each start writes their
// keys' neutral values into the app's mh4u.ini (the break: a player who had turned one on kept it, unseen, in the file),
// with the HUD map part's move (Heavenfall's HUD Layout places the minimap) and the supply box's wait (Heavenfall's No
// Supply Box Delay decides), and takes out the app's old kick; every other line stays as it was
void the_start_writes_the_neutral_values() {
    const std::vector<std::string> in = {"# MH4U for Android: the port's options", "fps = 60", "damage_numbers = on",
                                         "kick = ZR", "  fov = 1.4", "# a comment", "hud_map = 10 5 1.2 0",
                                         "weapon_tree = off", "target = ZL"};
    bool changed = false;
    const std::vector<std::string> out = Y::NeutralIni(in, &changed);
    std::set<std::string> lines(out.begin(), out.end());
    bool ok = changed && lines.count("fps = 60") && lines.count("# a comment") && lines.count("target = ZL") &&
              lines.count("damage_numbers = off") && lines.count("fov = 1") && lines.count("weapon_tree = off") &&
              lines.count("hud_map = 0 0") && lines.count("supply_box_wait = on") && !lines.count("kick = ZR") &&
              out.front() == in.front();
    for (const Y::Entry& e : Y::kTable) {
        if (!std::strcmp(e.key, "RightStick")) continue;  // (mh4u-app.ini's)
        ok = ok && lines.count(std::string(e.key) + " = " + e.neutral) == 1;
    }
    report("each start writes every key Heavenfall sets at its neutral value and drops the kick", ok);
    bool again = true;
    const std::vector<std::string> twice = Y::NeutralIni(out, &again);
    report("a file already neutral is left as it is", !again && twice == out);
    report("the right stick is not an mh4u.ini key", !lines.count("RightStick = cstick"));
    // the map part: its move and size go (Heavenfall's HUD Layout places the minimap), its hidden flag stays (the touch
    // controls' Map button shows and hides the map with it)
    bool hidden_changed = false;
    const std::vector<std::string> hidden = Y::NeutralIni({"hud_map = 10 5 1.2 1"}, &hidden_changed);
    report("a hidden map stays hidden, at its place", hidden_changed && hidden.front() == "hud_map = 0 0 1 1");
}

}  // namespace

// B234: with Heavenfall's code mod the app's Town actions go (single-screen mode draws the Guild Card and Hunters for
// Hire on the top screen, which the actions' enlarged touch screen covered), with their binding's row; without the mod
// they stay (the break: the list over an empty touch screen, or the feature gone for a player without Heavenfall)
void town_actions_go_with_heavenfall() {
    report("the Town actions only without Heavenfall's mod", !Y::TownActions(true) && Y::TownActions(false));
    report("the Town actions' binding row goes, no other", Y::Gone("TownMenu") && !Y::Gone("R3") && !Y::Gone("fov"));
}

// 4u-native 1.0.2.5's Move the HUD for touch moves the game's map from the game's place; Heavenfall's HUD Layout places the
// minimap (B218): with the mod the row goes and the map is never moved, whatever the setting; without it the setting
// decides (the break: Heavenfall's minimap pushed left by the app, or the feature gone for a player without Heavenfall)
void move_hud_goes_with_heavenfall() {
    report("Move the HUD for touch's row goes", Y::Gone("MoveHUD") && !Y::Gone("LongPressHide"));
    report("the map is never moved with Heavenfall's mod", !Y::MoveHud(true, true) && !Y::MoveHud(true, false));
    report("without the mod the setting decides", Y::MoveHud(false, true) && !Y::MoveHud(false, false));
}

// B236: with Heavenfall's single-screen mode the hunt's touch SELECT is the kick (a touch-only player had none): shown by
// default, and in a quest, outside a menu, it kicks unless Mod Settings' Kick (SELECT) is off or the game's Options >
// START is Kick (then SELECT opens the menu). The break: the kick's icon on a SELECT that opens the menu, or no kick
void select_is_the_kick_with_single_screen() {
    report("SELECT shown by default only with Heavenfall's single screen",
           Y::SelectShownByDefault(true, true) && !Y::SelectShownByDefault(true, false) &&
               !Y::SelectShownByDefault(false, true));
    report("in a quest, outside menus, SELECT kicks with the row on or unknown and START at Menu",
           Y::SelectKicks(true, true, false, 1, 0) && Y::SelectKicks(true, true, false, -1, -1));
    report("SELECT does not kick in a town, a menu, with the row off, START at Kick or two screens",
           !Y::SelectKicks(true, false, false, 1, 0) && !Y::SelectKicks(true, true, true, 1, 0) &&
               !Y::SelectKicks(true, true, false, 0, 0) && !Y::SelectKicks(true, true, false, 1, 1) &&
               !Y::SelectKicks(false, true, false, 1, 0));
}

int main() {
    town_actions_go_with_heavenfall();
    move_hud_goes_with_heavenfall();
    select_is_the_kick_with_single_screen();
    the_start_writes_the_neutral_values();
    passes_through_without_the_mod();
    takes_the_neutral_value_with_the_mod();
    table_is_well_formed();
    right_stick_row_yields_with_its_followers();
    routing_of_the_camera_turn();
    extra_pad_is_always_on_with_heavenfall();
    followers_follow_a_listed_leader();
    std::printf("%s\n", failed ? "FAILED" : "all passed");
    return failed;
}
