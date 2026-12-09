// MH4U for PC: what the Escape key does over the game (pc_input.cpp's pc_settings_key, from pc_main.cpp's event loop
// before the chat key, the controls and the menus see the key). As F1, it opens the settings and lets the captured mouse go for good (a click on
// the game captures it again). Whatever Escape closes or cancels keeps it first, as before: the settings' own menu (its Back, a key being
// chosen, a question, its keyboard), the thanks card, the list of the controls, the touch controls' and HUD editor and a
// text being typed (the game's text panel); then, as Android's Back does, the Smithy's weapon tree and the town's list or
// large touch screen close. Pure, for the host tests (app_native/tests/pc_escape_test.cpp).
#pragma once

namespace pc_escape {

// What is open as Escape goes down
struct Open {
    bool menu = false;         // the settings as a menu over the game (ui_menu_up; not the chat window afloat alone)
    bool thanks = false;       // the thanks card (settings_panel_thanks_open)
    bool help = false;         // the list of the controls (pc_help_open)
    bool editor = false;       // the touch controls' and HUD editor (touch_editing)
    bool text = false;         // a text being typed: the game's text panel, or any text input on
    bool weapon_tree = false;  // the Smithy's weapon tree (weapon_tree_is_open)
    bool town = false;         // the town's list, one of its actions under way or its large touch screen (town_busy)
};

enum class Does {
    Pass,        // theirs: the key goes on its usual way (ui_event: the menu's Back, the card, the list, the editor, the text)
    WeaponTree,  // closes the Smithy's weapon tree (weapon_tree_back)
    Town,        // closes the town's list or its large touch screen (town_back)
    Settings,    // opens the settings, as F1 does
};

constexpr Does route(const Open& o) {
    if (o.menu || o.thanks || o.help || o.editor || o.text) return Does::Pass;
    if (o.weapon_tree) return Does::WeaponTree;  // (Android's Back: the tree first, then the town's module, ui.cpp)
    if (o.town) return Does::Town;
    return Does::Settings;
}

// Whether the Escape or F1 that was just routed lets the captured mouse go for good: only the one that opens the settings
// (the mouse stays free after they close: a click on the game's picture captures it again; it does not come back by itself)
constexpr bool LetsMouseGo(Does does, bool settings_were_open) { return does == Does::Settings && !settings_were_open; }

}  // namespace pc_escape
