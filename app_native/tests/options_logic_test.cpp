// Host tests of options_logic.h (the settings panel's search and "Changed by you" matching): plain C++17, no framework.
// Build and run: app_native/tests/run_tests.sh
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../options_logic.h"

static int failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

using optlogic::Value;

int main() {
    // fold: case and accents go, so "Camara" finds "Cámara" and "HUD" finds "hud"
    CHECK(optlogic::fold("HUD size") == "hud size");
    CHECK(optlogic::fold("C\xC3\xA1mara") == "camara");                  // á
    CHECK(optlogic::fold("C\xC3\x81MARA") == "camara");                  // Á
    CHECK(optlogic::fold("Tama\xC3\xB1o del men\xC3\xBA") == "tamano del menu");  // ñ ú
    CHECK(optlogic::fold("Pingüino") == "pinguino");                      // ü as the source file's UTF-8
    CHECK(optlogic::fold("\xC2\xBF" "Qu\xC3\xA9?") == "\xC2\xBF" "que?");   // ¿ and ? are kept, é goes
    CHECK(optlogic::fold("Stra\xC3\x9F" "e") == "strasse");              // ß
    CHECK(optlogic::fold("") == "");
    CHECK(optlogic::fold("\xE2\x80\xBA arrow") == "\xE2\x80\xBA arrow");  // what is not a Latin-1 letter stays as it is

    // matches: every word of the query is somewhere in the label
    CHECK(optlogic::matches("hud size", "hud"));
    CHECK(optlogic::matches("hud size", "size hud"));
    CHECK(!optlogic::matches("hud size", "fps"));
    CHECK(optlogic::matches("anything", ""));      // nothing typed: everything
    CHECK(optlogic::matches("anything", "   "));
    CHECK(!optlogic::matches("", "a"));

    // search: both languages count; word starts first, then the rest, each in its own order
    const std::vector<optlogic::Label> labels = {
        {"fps counter", "contador de fps"},      // 0
        {"hud size", "tamano del hud"},          // 1
        {"frame rate limit", "limite de fps"},   // 2
        {"shadows", "sombras"},                  // 3
        {"fast scaling", "escalado rapido"},     // 4
    };
    std::vector<int> hit = optlogic::search(labels, "FPS");
    CHECK((hit == std::vector<int>{0, 2}));
    hit = optlogic::search(labels, "tamaño");
    CHECK((hit == std::vector<int>{1}));
    hit = optlogic::search(labels, "SOMBRAS");
    CHECK((hit == std::vector<int>{3}));
    hit = optlogic::search(labels, "hud");
    CHECK((hit == std::vector<int>{1}));
    hit = optlogic::search(labels, "ra");  // (rate, rapido: word starts, in the list order; then sombras)
    CHECK((hit == std::vector<int>{2, 4, 3}));  // "sombras" has it in the middle
    // a word start comes before the middle of a word, whatever their order in the list
    const std::vector<optlogic::Label> ranked = {{"scar", "cicatriz"}, {"arm", "brazo"}, {"charm", "encanto"}};
    hit = optlogic::search(ranked, "ar");
    CHECK((hit == std::vector<int>{1, 0, 2}));
    // the Spanish name's word start counts as the label's
    hit = optlogic::search(ranked, "bra");
    CHECK((hit == std::vector<int>{1}));
    hit = optlogic::search(labels, "zzz");
    CHECK(hit.empty());
    hit = optlogic::search(labels, "");
    CHECK(hit.size() == labels.size());
    // a Spanish phone: the English name still finds it
    hit = optlogic::search(labels, "limit rate");
    CHECK((hit == std::vector<int>{2}));

    // changed: a row whose value differs from its default's, by id; the rows only one side has are not "changed"
    const std::vector<Value> now = {{"a", "On", 1}, {"b", "50%", -1}, {"c", "x", -1}, {"only.now", "1", -1}};
    const std::vector<Value> def = {{"a", "Off", 0}, {"b", "50%", -1}, {"c", "y", -1}, {"only.default", "1", -1}};
    const std::vector<int> changed = optlogic::changed(now, def);
    CHECK((changed == std::vector<int>{0, 2}));
    CHECK(optlogic::changed(now, now).empty());
    CHECK(optlogic::changed({}, def).empty());
    // a switch's value text can be the same while the switch is not: the switch counts
    CHECK((optlogic::changed({{"s", "On", 1}}, {{"s", "On", 0}}) == std::vector<int>{0}));

    // sections: the first part of a page id, the section's place in the list
    CHECK(optlogic::section_of("graphics/screen") == "graphics");
    CHECK(optlogic::section_of("graphics") == "graphics");
    CHECK(optlogic::section_of("") == "");
    CHECK(optlogic::in_page("graphics/screen", "graphics"));
    CHECK(optlogic::in_page("graphics", "graphics"));
    CHECK(!optlogic::in_page("graphicsx", "graphics"));
    CHECK(!optlogic::in_page("graphics", "graphics/screen"));

    // Home's Options: what it leaves out is what the panel has now (a row, page or entry renamed or moved would be left in)
    CHECK(optlogic::hidden_row("restart") && !optlogic::hidden_row("theme"));
    CHECK(optlogic::hidden_page("multiplayer/chat") && optlogic::hidden_page("mods/cheats") && !optlogic::hidden_page("multiplayer"));
    CHECK(optlogic::hidden_entry("multiplayer", 40) && !optlogic::hidden_entry("multiplayer", 20));
    CHECK(optlogic::hidden_entry("multiplayer/hubs", 5));  // (a hidden page's entries go with it)
#ifdef SETTINGS_PANEL_CPP
    {
        std::ifstream in(SETTINGS_PANEL_CPP, std::ios::binary);
        std::stringstream all;
        all << in.rdbuf();
        const std::string source = all.str();
        CHECK(source.size() > 100000);
        auto has = [&](const std::string& text) { return source.find(text) != std::string::npos; };
        for (const std::string& id : optlogic::hidden_row_ids())
            if (!has("\"" + id + "\"")) { std::printf("FAIL no row \"%s\" in the panel\n", id.c_str()); ++failures; }
        for (const std::string& id : optlogic::hidden_page_ids())
            if (!has("MENU_PAGE(\"" + id + "\"")) { std::printf("FAIL no page \"%s\" in the panel\n", id.c_str()); ++failures; }
        for (const optlogic::EntryAt& e : optlogic::hidden_entry_ats())
            if (!has("MENU_ENTRY(\"" + std::string(e.page) + "\", " + std::to_string(e.order) + ",")) {
                std::printf("FAIL no entry \"%s\", %d in the panel\n", e.page, e.order);
                ++failures;
            }
    }
#endif

    if (failures == 0) std::printf("all passed\n");
    return failures;
}
