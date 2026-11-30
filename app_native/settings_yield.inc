// BEGIN heavenfall
// The app's settings that Heavenfall's code mod also has (mh4n port/src/yield_table.h). The app works only with Heavenfall,
// so the panel has none of those rows: Heavenfall's own settings are the only ones. Their keys stay at the neutral values
// each start writes (first_run.cpp, yield_table.h NeutralIni), and the hooks take those values while the mod is on
// (hooks.cpp, through Port::Yield::Apply). Included by settings_panel.cpp after note(); menu_entry (the menu's places)
// puts every entry's rows through it, and the Buttons list does for the weapon tree's button. Whether the mod is on is the
// runtime's own answer (android_main.cpp): the Cheats page and the sections' names ask it.
bool heavenfall_yields() { return Port::Yield::On(); }

// Rows[from..] that the table lists (a leader or a follower), or of the app's features that go with Heavenfall (Gone, B234):
// left out, with the note lines under them
void yield_drop(std::vector<Row>& rows, size_t from) {
    for (size_t i = from; i < rows.size();) {
        const Row& r = rows[i];
        if (r.header || r.note || r.key.empty() ||
            !(Port::Yield::FindRow(r.key.c_str()) || Port::Yield::Gone(r.key.c_str()))) {  // (B234: the app's rows that go)
            i++;
            continue;
        }
        const std::string id = r.id;
        rows.erase(rows.begin() + (long)i);
        while (i < rows.size() && rows[i].note && rows[i].id.rfind(id + ".", 0) == 0) rows.erase(rows.begin() + (long)i);
    }
}

// A header with no row under it before the next header (its rows were Heavenfall's): left out, with its notes
void drop_empty_headers(std::vector<Row>& rows) {
    for (size_t i = 0; i < rows.size();) {
        if (!rows[i].header) {
            i++;
            continue;
        }
        size_t j = i + 1;
        bool content = false;
        for (; j < rows.size() && !rows[j].header; j++) content = content || !rows[j].note;
        if (content) {
            i = j;
            continue;
        }
        rows.erase(rows.begin() + (long)i, rows.begin() + (long)j);
    }
}
// END heavenfall
