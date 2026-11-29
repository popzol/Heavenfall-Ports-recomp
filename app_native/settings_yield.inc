// BEGIN heavenfall
// The app's settings that Heavenfall's code mod also has (mh4n port/src/yield_table.h): while that mod is on the rows are
// greyed and say where Heavenfall sets them, and the hooks stop acting on them (hooks.cpp, through Port::Yield::Apply).
// Included by settings_panel.cpp after note(); menu_entry (the menu's places) puts every entry's rows through it, and the
// Buttons list does for the weapon tree's button. Whether it is on is the runtime's own answer (android_main.cpp), so a
// row never says "Heavenfall sets this" for a setting that still acts.
bool heavenfall_yields() { return Port::Yield::On(); }

// Rows[from..] that the table lists: greyed, "Heavenfall's" as the value, and a line under each one with the place.
void yield_mark(std::vector<Row>& rows, size_t from) {
    if (!heavenfall_yields()) return;
    for (size_t i = from; i < rows.size(); i++) {
        Row& r = rows[i];
        if (r.header || r.note || r.key.empty()) continue;
        const Port::Yield::Entry* e = Port::Yield::FindRow(r.key.c_str());
        if (!e) continue;
        std::string place = say(e->place_en, e->place_es);
        // (Heavenfall's page is a section of its own now, no longer under Mods & Cheats: the table's place without it)
        for (const char* old : {"Mods & Cheats, ", "Mods y trucos, "})
            if (place.compare(0, strlen(old), old) == 0) place.erase(0, strlen(old));
        const std::string sentence = std::string(say("Heavenfall sets this: ", "Esto lo ajusta Heavenfall: ")) + place;
        r.enabled = false, r.cold = false;
        r.toggle = -1, r.number = false, r.menu = false, r.arrow = false;
        r.adjust = nullptr, r.activate = nullptr, r.slide = nullptr;
        r.value = say("Heavenfall's", "De Heavenfall");
        r.help = sentence + say(". What you set here is kept and acts again without Heavenfall.",
                                ". Lo que pongas aquí se guarda y vuelve a actuar sin Heavenfall.");
        Row line;
        line.id = r.id + ".yield", line.title = sentence;
        line.note = true, line.enabled = false;
        rows.insert(rows.begin() + (long)i + 1, std::move(line));
        i++;  // (the line just put in)
    }
}
// END heavenfall
