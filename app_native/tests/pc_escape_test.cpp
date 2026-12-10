// Host tests of pc/pc_escape.h (the PC's Escape over the game: the settings as F1, unless something open takes it first):
// plain C++17, no framework. Build and run: app_native/tests/run_tests.sh
#include <cstdio>

#include "../pc/pc_escape.h"

static int failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

using pc_escape::Does;
using pc_escape::Open;
using pc_escape::route;

int main() {
    // nothing open over the game: Escape opens the settings, as F1 does
    CHECK(route(Open{}) == Does::Settings);

    // catches Escape opening the settings over something it closes or cancels now: each of them keeps it
    {
        Open o;
        o.menu = true;  // (the menu's Back, a key being chosen, a question, the menu's keyboard)
        CHECK(route(o) == Does::Pass);
    }
    {
        Open o;
        o.thanks = true;
        CHECK(route(o) == Does::Pass);
    }
    {
        Open o;
        o.help = true;  // (the list of the controls: Esc hides it)
        CHECK(route(o) == Does::Pass);
    }
    {
        Open o;
        o.editor = true;  // (the touch controls' and HUD editor: Esc cancels it)
        CHECK(route(o) == Does::Pass);
    }
    {
        Open o;
        o.text = true;  // (the game's text panel: Esc puts it away)
        CHECK(route(o) == Does::Pass);
    }

    // catches the weapon tree or the town's list staying open under the settings: Escape closes them, as Android's Back
    {
        Open o;
        o.weapon_tree = true;
        CHECK(route(o) == Does::WeaponTree);
    }
    {
        Open o;
        o.town = true;
        CHECK(route(o) == Does::Town);
    }
    {
        Open o;
        o.weapon_tree = o.town = true;  // (the tree first, as ui.cpp's Back)
        CHECK(route(o) == Does::WeaponTree);
    }

    // every mix: what keeps the key wins over the weapon tree and the town; the settings only with nothing open
    for (int bits = 0; bits < 128; bits++) {
        Open o;
        o.menu = bits & 1, o.thanks = bits & 2, o.help = bits & 4, o.editor = bits & 8, o.text = bits & 16;
        o.weapon_tree = bits & 32, o.town = bits & 64;
        const Does d = route(o);
        if (bits & 31) CHECK(d == Does::Pass);
        else if (bits & 32) CHECK(d == Does::WeaponTree);
        else if (bits & 64) CHECK(d == Does::Town);
        else CHECK(d == Does::Settings);
    }

    // catches the mouse coming back by itself when the settings close: opening them (Esc or F1) lets the captured mouse go
    // for good, one click on the game captures it again; closing them, or an Escape that only closed something else, lets
    // nothing go (the mouse is free already, or it stays the game's)
    CHECK(pc_escape::LetsMouseGo(Does::Settings, false));   // (Esc or F1 opening the settings)
    CHECK(!pc_escape::LetsMouseGo(Does::Settings, true));   // (F1 again closing them: nothing to let go)
    CHECK(!pc_escape::LetsMouseGo(Does::WeaponTree, false) && !pc_escape::LetsMouseGo(Does::Town, false));
    CHECK(!pc_escape::LetsMouseGo(Does::Pass, false));

    if (failures == 0) std::printf("pc_escape_test: all passed\n");
    return failures;
}
