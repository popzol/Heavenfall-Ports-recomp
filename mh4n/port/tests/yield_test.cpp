// The app's settings that yield to Heavenfall's code mod (src/yield_table.h), on the host: `yield_test` prints PASS or
// FAIL for each test and exits with the number that failed (run_yield_test.sh). The table against the settings panel's
// and the hooks' keys is checked by the app's JVM test (YieldTest).
#include "../src/yield_table.h"
#include "../src/game_addr.h"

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
                    !std::strcmp(e.neutral, "1.00"));  // (the monster health's factors: the game's)
        ok = ok && std::strcmp(e.place_en, e.place_es) != 0;  // (a place named in both languages)
    }
    report("the table lists each key and row once, with its neutral value and its place in both languages", ok);
    // the twelve the player named, then the 1.0.2.6 features Heavenfall's own code does (Skip scenes with A, Eat and drink
    // faster, Caravan quests in the Gathering Hall) and the Monster health page's five factors
    report("the table has the twelve rows the player named and eight of 4u-native 1.0.2.6's",
           sizeof Y::kTable / sizeof Y::kTable[0] == 20);
}

// 4u-native 1.0.2.6's Skip scenes with A, Eat and drink faster, Caravan quests in the Gathering Hall and Monster health are
// Heavenfall's own code's (the three comforts: Mod Settings' options 57 to 59; the health: Heavenfall's difficulty engine):
// each key takes its neutral value with the mod (the break: both the app's feature and Heavenfall's acting at once: scenes
// skipped twice, a hall's list built twice, the monsters' health scaled by two engines), and without the mod the player's
// value passes. Small monsters synced is the app's own and stays.
void the_internal_features_of_1026_yield() {
    struct Want {
        const char* key;
        const char* neutral;
    };
    const Want wanted[] = {{"event_skip", "off"},     {"eat_fast", "off"},       {"village_in_hub", "off"},
                           {"monster_hp_1", "1.00"},  {"monster_hp_2", "1.00"},  {"monster_hp_3", "1.00"},
                           {"monster_hp_4", "1.00"},  {"monster_hp_village", "1.00"}};
    bool ok = true;
    for (const Want& w : wanted) {
        const Y::Entry* e = Y::Find(w.key);
        ok = ok && e && std::strcmp(e->neutral, w.neutral) == 0 && std::strcmp(e->row, w.key) == 0;
        Y::SetOn(true);
        ok = ok && Y::Apply(w.key, "3.00") == w.neutral && Y::Apply(w.key, "faster") == w.neutral;
        Y::SetOn(false);
        ok = ok && Y::Apply(w.key, "3.00") == "3.00";
    }
    report("Skip scenes, Eat and drink faster, the Caravan in the Hall and the monsters' health yield to Heavenfall", ok);
    Y::SetOn(true);
    report("Sync small monsters stays the app's", Y::Find("sync_small_monsters") == nullptr &&
                                                      Y::Apply("sync_small_monsters", "on") == "on");
    Y::SetOn(false);
}

// The app's monster health (the difficulty table scaled by the hunters of a quest, the hall host's values told to its
// guests) only acts without Heavenfall's code mod: with it Heavenfall's difficulty engine sets the health and the table is
// never written (the break: two engines on the same table)
void the_monster_health_never_acts_with_heavenfall() {
    report("the app's monster health acts only without Heavenfall's mod", !Y::MonsterHealthActs(true) && Y::MonsterHealthActs(false));
    report("the hall host's health message goes only without Heavenfall's mod", !Y::HostHealthMessages(true) && Y::HostHealthMessages(false));
}

// The two old eating cheats (the app's own up to 1.0.2.5) become Eat and drink faster when they were on: with Heavenfall's
// mod nothing is carried over (the break: a player's old cheat turning the app's eating speed on beside Heavenfall's)
void the_old_eating_cheats_turn_nothing_on() {
    report("with Heavenfall's mod the old eating cheats turn nothing on",
           Y::EatFastCarried(true, "on").empty() && Y::EatFastCarried(true, "faster").empty());
    report("without it the one that was on is carried over", Y::EatFastCarried(false, "on") == "on" &&
                                                                 Y::EatFastCarried(false, "faster") == "faster" &&
                                                                 Y::EatFastCarried(false, "").empty());
}

// The camera choice (a player's report on 1.1.1: the port's own turn was snappier than the game's C-stick through Better
// Camera, which glides): the right stick's row is the player's again, Camera: Port's / Game's (Better Camera), with the
// stick's speed and its two inverts; none of them yields
void camera_row_is_the_players() {
    report("the right stick is no row of the table (it is the Camera choice)",
           Y::Find("RightStick") == nullptr && Y::FindRow("RightStick") == nullptr);
    bool ok = true;
    for (const char* row : {"StickSpeed", "InvertX", "InvertY"}) ok = ok && Y::FindRow(row) == nullptr;
    report("the stick's speed and its two inverts are the player's rows again", ok);
    Y::SetOn(true);
    report("with Heavenfall the setting stays the player's", Y::Apply("RightStick", "camera") == "camera");
    Y::SetOn(false);
}

// Where the right stick, the keys, the mouse, the touch drag and the gyro go (TurnsPortCamera's arguments: the source,
// the game's camera hook running, the Camera choice is the game's (C-stick), Heavenfall's code mod on, the stick
// reaching the game now: L held or a menu of the game's open)
void routing_of_the_camera_turn() {
    using Y::Source;
    auto camera = [](Source s, bool hook, bool cstick, bool yield, bool to_game) {
        return Y::TurnsPortCamera(s, hook, cstick, yield, to_game);
    };
    report("Port's camera, hook running, Heavenfall on: the port's own turn (the report: the game's glided)",
           camera(Source::Stick, true, false, true, false));
    report("the touch drag, the mouse and the gyro too", camera(Source::Drag, true, false, true, false));
    report("Port's camera with L held or a menu open: the C-stick (the Radial Menu and Edit Slots are aimed with it, B187)",
           !camera(Source::Stick, true, false, true, true) && !camera(Source::Drag, true, false, true, true));
    report("Game's camera with Heavenfall: everything is the C-stick (Better Camera)",
           !camera(Source::Stick, true, true, true, false) && !camera(Source::Drag, true, true, true, false));
    report("no hook (a town, the scope): the C-stick",
           !camera(Source::Stick, false, false, true, false) && !camera(Source::Drag, false, false, true, false));
    report("without Heavenfall, stick on Camera: the port's", camera(Source::Stick, true, false, false, false));
    report("without Heavenfall, stick on C-stick: the C-stick, the drag still the port's (upstream's)",
           !camera(Source::Stick, true, true, false, false) && camera(Source::Drag, true, true, false, false));
    report("without Heavenfall L and the menus change nothing", camera(Source::Stick, true, false, false, true));
}

void the_stick_reaches_the_game_with_l_or_a_menu() {
    report("L held with the Radial Menu on (or unknown, an older set): the stick reaches the game",
           Y::StickToGameNow(false, true, 1) && Y::StickToGameNow(false, true, -1));
    report("L held with the Radial Menu off: the stick stays on the port's camera (cycling items keeps camera control)",
           !Y::StickToGameNow(false, true, 0));
    report("a menu of the game's open (Edit Slots, the lists): the stick reaches the game even with the wheel off",
           Y::StickToGameNow(true, false, 1) && Y::StickToGameNow(true, false, 0) &&
               Y::StickToGameNow(true, false, -1) && Y::StickToGameNow(true, true, 0));
    report("neither L nor a menu: the port's turn",
           !Y::StickToGameNow(false, false, 1) && !Y::StickToGameNow(false, false, 0) &&
               !Y::StickToGameNow(false, false, -1));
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

// Heavenfall Beta starts with the glow, the far blur and the dither pattern off (its emulator build's defaults): on the PC
// with Heavenfall's code mod a key the player never set starts off, and one the player saved (on or off) is never touched
// (the break: the port's own defaults, glow and blur on and dithering at 1x, in a game the mod made sharp)
void the_picture_starts_sharp_without_touching_a_saved_value() {
    bool changed = false;
    const std::vector<std::string> fresh = Y::SharpIni({"# the port's options", "fps = 60"}, true, &changed);
    std::set<std::string> lines(fresh.begin(), fresh.end());
    report("a file without the keys gets them off", changed && lines.count("bloom = off") && lines.count("depth_of_field = off") &&
                                                         lines.count("dither = off") && fresh.front() == "# the port's options");
    report("the motion blur, radial blur and haze are not in it", !lines.count("motion_blur = off") && !lines.count("radial_blur = off") &&
                                                                     !lines.count("haze = off"));
    const std::vector<std::string> saved = Y::SharpIni({"bloom = on", "  dither = on", "depth_of_field = off"}, true, &changed);
    report("a saved value, on or off, stays as the player left it", !changed && saved.size() == 3 && saved[0] == "bloom = on" &&
                                                                        saved[1] == "  dither = on" && saved[2] == "depth_of_field = off");
    const std::vector<std::string> part = Y::SharpIni({"bloom = on"}, true, &changed);
    report("only the missing keys are added", changed && part.size() == 3 && part[0] == "bloom = on" &&
                                                  part[1] == "depth_of_field = off" && part[2] == "dither = off");
    bool again = true;
    const std::vector<std::string> twice = Y::SharpIni(fresh, true, &again);
    report("a second start adds nothing", !again && twice == fresh);
    bool with_none = true;
    const std::vector<std::string> without = Y::SharpIni({"fps = 60"}, false, &with_none);
    report("without Heavenfall's mod the port's own defaults stay", !with_none && without.size() == 1);
}

}  // namespace

// B234: with Heavenfall's code mod the app's Town actions go (single-screen mode draws the Guild Card and Hunters for
// Hire on the top screen, which the actions' enlarged touch screen covered), with their binding's row; without the mod
// they stay (the break: the list over an empty touch screen, or the feature gone for a player without Heavenfall)
void town_actions_go_with_heavenfall() {
    report("the Town actions only without Heavenfall's mod", !Y::TownActions(true) && Y::TownActions(false));
    // the controls list (F2) shows only keys that act: the app's weapon tree button and the right stick's click as its tree
    // yield to Heavenfall's Smithy View as the Town actions do (the break: a list of keys that do nothing)
    report("the app's weapon tree button only without Heavenfall's mod", !Y::PortWeaponTree(true) && Y::PortWeaponTree(false));
    report("the controls list shows each yielded feature's keys only with the feature",
           Y::ControlsListHas("town_actions", false) && !Y::ControlsListHas("town_actions", true) &&
               Y::ControlsListHas("weapon_tree", false) && !Y::ControlsListHas("weapon_tree", true) &&
               Y::ControlsListHas("camera", true) && Y::ControlsListHas("lock_on", true));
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
    report("monster table words across the 178 MiB application region",
           Port::DataPointer(0x38001000) && Port::DataPointer(0x3b1ffffc) &&
           !Port::DataPointer(0x3b200000) && !Port::DataPointer(0x38001001));
    town_actions_go_with_heavenfall();
    move_hud_goes_with_heavenfall();
    select_is_the_kick_with_single_screen();
    the_start_writes_the_neutral_values();
    the_picture_starts_sharp_without_touching_a_saved_value();
    passes_through_without_the_mod();
    takes_the_neutral_value_with_the_mod();
    table_is_well_formed();
    the_internal_features_of_1026_yield();
    the_monster_health_never_acts_with_heavenfall();
    the_old_eating_cheats_turn_nothing_on();
    camera_row_is_the_players();
    the_stick_reaches_the_game_with_l_or_a_menu();
    routing_of_the_camera_turn();
    extra_pad_is_always_on_with_heavenfall();
    followers_follow_a_listed_leader();
    std::printf("%s\n", failed ? "FAILED" : "all passed");
    return failed;
}
