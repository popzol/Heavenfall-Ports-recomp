// BEGIN heavenfall: the settings panel's column of sections and the page ids that moved, the parts that are plain text
// (settings_panel.cpp and settings_find.inc use them; app_native/tests/panel_sections_test.cpp runs them on the host):
// which sections the column shows and in what order (Heavenfall's own first, while Heavenfall is installed), the section
// the panel opens on, a section's name, where an id kept from before lands, and the pages of Heavenfall's Mod Settings
// groups. Header only, standard C++ only.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace sections {

// A section of the column: its id (a page id: the pages one level down are "<id>/...") and its name (English: tr)
struct Section {
    const char* id;
    const char* name;
};

// Every section, in the column's order: Heavenfall first, Credits & Licenses last (a smaller plate under the others)
inline const std::vector<Section>& all() {
    static const std::vector<Section> list = {{"heavenfall", "Heavenfall"}, {"controls", "Controls"},
                                              {"graphics", "Graphics & Audio"}, {"gameplay", "Gameplay"},
                                              {"multiplayer", "Multiplayer"}, {"mods", "Mods & Cheats"},
                                              {"system", "System"}, {"about", "Credits & Licenses"}};
    return list;
}

inline bool is(const Section& s, const char* id) { return std::string(s.id) == id; }
inline bool is_about(const Section& s) { return is(s, "about"); }

// The sections the column shows: every one, Heavenfall's only with Heavenfall installed
inline std::vector<Section> shown(bool heavenfall) {
    std::vector<Section> out;
    for (const Section& s : all())
        if (heavenfall || !is(s, "heavenfall")) out.push_back(s);
    return out;
}

// A section's place in the column, -1 when it is not there
inline int index_of(const std::vector<Section>& list, const std::string& id) {
    for (std::size_t i = 0; i < list.size(); ++i)
        if (id == list[i].id) return static_cast<int>(i);
    return -1;
}

// The section the panel opens on the first time in a process: the one it was left on (kept in mh4u-app.ini), else the
// column's first
inline int start(const std::vector<Section>& list, const std::string& remembered) {
    const int at = index_of(list, remembered);
    return at >= 0 ? at : 0;
}

// A section's name as the column shows it (English: tr): Mods & Cheats is Mods while the app's Cheats page is hidden
// (Heavenfall's cheats are on its own page)
inline const char* name(const Section& s, bool cheats_hidden) {
    return cheats_hidden && is(s, "mods") ? "Mods" : s.name;
}

// The page an id kept from before is now (a deep link, a search hit): Heavenfall's page and its Mod Settings were under
// Mods & Cheats; every other id is as it was
inline std::string canonical(const std::string& page) {
    static const std::string old = "mods/heavenfall";
    if (page.compare(0, old.size(), old) != 0 || (page.size() > old.size() && page[old.size()] != '/')) return page;
    return "heavenfall";
}

// Heavenfall's Mod Settings: each group at the top of the rows file a page of its own under Heavenfall
inline std::string modset_page(std::size_t n) { return "heavenfall/ms/" + std::to_string(n); }

// The group a page id is (its place in the rows file), -1 for any other page
inline int modset_index(const std::string& page) {
    static const std::string prefix = "heavenfall/ms/";
    if (page.size() <= prefix.size() || page.compare(0, prefix.size(), prefix) != 0) return -1;
    int n = 0;
    for (std::size_t i = prefix.size(); i < page.size(); ++i) {
        if (page[i] < '0' || page[i] > '9' || n > 100000) return -1;
        n = n * 10 + (page[i] - '0');
    }
    return n;
}

}  // namespace sections
// END heavenfall
