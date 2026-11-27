// The app's settings that yield to Heavenfall's code mod (src/yield_table.h), on the host: `yield_test` prints PASS or
// FAIL for each test and exits with the number that failed (run_yield_test.sh). The table against the settings panel's
// and the hooks' keys is checked by the app's JVM test (YieldTest).
#include "../src/yield_table.h"

#include <cstdio>
#include <cstring>
#include <set>
#include <string>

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
        ok = ok && (!std::strcmp(e.neutral, "off") || !std::strcmp(e.neutral, "100") || !std::strcmp(e.neutral, "1"));
        ok = ok && std::strcmp(e.place_en, e.place_es) != 0;  // (a place named in both languages)
    }
    report("the table lists each key and row once, with its neutral value and its place in both languages", ok);
    report("the table has the twelve rows the player named", sizeof Y::kTable / sizeof Y::kTable[0] == 12);
}

void followers_follow_a_listed_leader() {
    bool ok = true;
    for (const Y::Follower& f : Y::kFollowers) ok = ok && Y::Find(f.leader) != nullptr && Y::FindRow(f.row) == Y::Find(f.leader);
    report("each follower row has a listed leader", ok);
    report("a row of the table finds its entry, an unknown row none",
           Y::FindRow("hud_size") == Y::Find("hud_size") && Y::FindRow("show_weapon_tree") == Y::Find("weapon_tree") &&
               Y::FindRow("fps") == nullptr && Y::FindRow("LockOn") == nullptr);
}

}  // namespace

int main() {
    passes_through_without_the_mod();
    takes_the_neutral_value_with_the_mod();
    table_is_well_formed();
    followers_follow_a_listed_leader();
    std::printf("%s\n", failed ? "FAILED" : "all passed");
    return failed;
}
