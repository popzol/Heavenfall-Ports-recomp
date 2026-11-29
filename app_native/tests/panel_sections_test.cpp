// Host tests of panel_sections.h (the settings panel's column of sections, the ids that moved, Mod Settings' pages) and a
// look at settings_panel.cpp for what must use them: plain C++17, no framework. Build and run: app_native/tests/run_tests.sh
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../panel_sections.h"

static int failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

static std::string read(const char* path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

// A file beside settings_panel.cpp
static std::string sibling(const char* name) {
    std::string path = SETTINGS_PANEL_CPP;
    return read((path.substr(0, path.rfind("settings_panel.cpp")) + name).c_str());
}

static std::vector<std::string> ids(const std::vector<sections::Section>& list) {
    std::vector<std::string> out;
    for (const sections::Section& s : list) out.push_back(s.id);
    return out;
}

int main() {
    // Heavenfall is the column's first section, only with Heavenfall installed; Credits & Licenses stays the last
    const std::vector<sections::Section> with = sections::shown(true), without = sections::shown(false);
    CHECK(ids(with) == (std::vector<std::string>{"heavenfall", "controls", "graphics", "gameplay", "multiplayer", "mods", "system", "about"}));
    CHECK(ids(without) == (std::vector<std::string>{"controls", "graphics", "gameplay", "multiplayer", "mods", "system", "about"}));
    CHECK(sections::is_about(with.back()) && sections::is_about(without.back()));
    CHECK(!sections::is_about(with.front()));

    // a section by its id, whatever the column holds
    CHECK(sections::index_of(with, "multiplayer") == 4);
    CHECK(sections::index_of(without, "multiplayer") == 3);
    CHECK(sections::index_of(without, "heavenfall") == -1);
    CHECK(sections::index_of(with, "nothing") == -1);

    // where the panel opens the first time in a process: the section remembered, else the first (Heavenfall when it is there)
    CHECK(sections::start(with, "") == 0);
    CHECK(sections::start(with, "system") == sections::index_of(with, "system"));
    CHECK(sections::start(without, "heavenfall") == 0);  // (remembered, but Heavenfall is gone: the first one)
    CHECK(sections::start(with, "about") == sections::index_of(with, "about"));
    CHECK(sections::start(with, "garbage") == 0);

    // Mods & Cheats is only "Mods" while the app's own cheats are hidden (Heavenfall's cheats are on its page)
    const sections::Section& mods = with[sections::index_of(with, "mods")];
    CHECK(std::strcmp(sections::name(mods, false), "Mods & Cheats") == 0);
    CHECK(std::strcmp(sections::name(mods, true), "Mods") == 0);
    CHECK(std::strcmp(sections::name(with[0], true), "Heavenfall") == 0);

    // ids kept from before Heavenfall had its own section (a deep link, a hit remembered) reach its pages
    CHECK(sections::canonical("mods/heavenfall") == "heavenfall");
    CHECK(sections::canonical("mods/heavenfall/settings") == "heavenfall");
    CHECK(sections::canonical("mods/heavenfallish") == "mods/heavenfallish");
    CHECK(sections::canonical("mods/cheats") == "mods/cheats");
    CHECK(sections::canonical("controls/pad") == "controls/pad");
    CHECK(sections::canonical("") == "");

    // Mod Settings' groups: one page each under Heavenfall, by their place in the rows file
    CHECK(sections::modset_page(0) == "heavenfall/ms/0");
    CHECK(sections::modset_page(6) == "heavenfall/ms/6");
    CHECK(sections::modset_index("heavenfall/ms/0") == 0);
    CHECK(sections::modset_index("heavenfall/ms/12") == 12);
    CHECK(sections::modset_index("heavenfall/ms/") == -1);
    CHECK(sections::modset_index("heavenfall/ms/x") == -1);
    CHECK(sections::modset_index("heavenfall/ms/1x") == -1);
    CHECK(sections::modset_index("heavenfall") == -1);
    CHECK(sections::modset_index("mods/heavenfall/settings") == -1);

    // the panel itself: no section table of its own, no fixed index for a section, no page left under Mods & Cheats for
    // Heavenfall, its rows on its own section, Mod Settings' pages made from the rows file, the app's buttons at its foot
    const std::string panel = read(SETTINGS_PANEL_CPP);
    CHECK(!panel.empty());
    CHECK(panel.find("const char* const page_names[") == std::string::npos);
    CHECK(panel.find("const char* const page_ids[") == std::string::npos);
    CHECK(panel.find("first_page(3)") == std::string::npos);
    CHECK(panel.find("PAGE_ABOUT") == std::string::npos);
    CHECK(panel.find("MENU_PAGE(\"mods/heavenfall\"") == std::string::npos);
    CHECK(panel.find("MENU_PAGE(\"mods/heavenfall/settings\"") == std::string::npos);
    CHECK(panel.find("MENU_ENTRY(\"heavenfall\", 10, heavenfall_rows") != std::string::npos);
    CHECK(panel.find("sections::modset_page(") != std::string::npos);
    CHECK(panel.find("app_bar_rows(") != std::string::npos);
    CHECK(panel.find("MENU_ENTRY(\"system\", 90, rows_system_90)") == std::string::npos);  // (the app's buttons left System)
    CHECK(panel.find("\"LastSection\"") != std::string::npos);
    // the FPS counter on Graphics & Audio's own page, after the frame rate limit (20)
    CHECK(panel.find("MENU_ENTRY(\"graphics\", 25, rows_graphics_fps") != std::string::npos);
    CHECK(panel.find("MENU_ENTRY(\"graphics/screen\", 85, rows_graphics_screen_85") == std::string::npos);
    const std::string find = sibling("settings_find.inc");
    CHECK(find.find("PAGES") == std::string::npos);
    CHECK(find.find("page_ids") == std::string::npos);
    const std::string chat = sibling("settings_chat.inc");
    CHECK(chat.find("first_page(3)") == std::string::npos);

    if (failures) std::printf("%d check(s) failed\n", failures);
    else std::printf("panel_sections_test: all passed\n");
    return failures;
}
