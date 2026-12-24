/* The interface's groups that Heavenfall's PC and Android app moves itself on its wider picture: the hunt's HUD, by the name
 * of each layout group (the app's HUD_OBJECTS, mh4n/port/src/hooks.cpp, holds their hashes). The mod's placement of the
 * menus (core/cheats/aspect_app.py) must leave them alone, or they move twice.
 *
 * The one list of both sides: the app builds against its exported copy (tools/release/export_android.py) and refuses to
 * compile when HUD_OBJECTS differs from it; tests/cheats/test_aspect_ratio.py holds the mod's table against it. A group the
 * app starts to move is added here first, and must be one of the HUD's layouts (hud/anchors.py hud_owned_layouts).
 *
 * The areas' maps, the hunting grounds' and their icons, which the app names by pattern, are not here: their layouts have
 * no entry in the table (hud/anchors.py run_anchor_table).
 */
#ifndef HF_APP_GROUPS_H
#define HF_APP_GROUPS_H

#define HF_APP_GROUPS(X) \
    X("ui202_time") X("ui202_stamina") X("ui202_tairyoku") X("ui202_kireaji") \
    X("ui202_aucher00") X("ui202_tati") X("ui202_a_bin") X("ui203_name_base00") \
    X("ui203_name_base01") X("ui203_name_base02") X("ui203_name_base03") X("ui203_call") \
    X("ui203_call_2") X("ui203_call_3") X("ui203_call_4") X("ui601_panel00") \
    X("ui601_target00") X("ui205_shita_ita") X("ui205_name_base") X("ui205_archer_base") \
    X("ui205_suji_waku") X("ui202_virus") X("ui202_kireaji_down") X("ui202_mushi") \
    X("ui202_slash_axe") X("ui202_souken") X("ui202_bowgun00") X("ui202_bowgun01") \
    X("ui202_hue") X("ui202_gunlance") X("ui202_guard_axe") X("ui202_reload") \
    X("ui202_tamakazu30") X("ui202_b_tama") X("ui202_panel_bin") X("ui202_panel_tama") \
    X("ui205_bowgun_base")

#endif
