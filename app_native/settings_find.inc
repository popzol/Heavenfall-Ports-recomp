// Search options and Changed by you (A15), the settings panel's two helpers for finding a row: the first rows of every
// section's page, the Search view (a text, and the rows whose names have its words, in English or Spanish, with or without
// accents) and the Changed view (every row whose value is not the one it comes with, each with Back to default, and all of
// them at once). Included by settings_panel.cpp after page_rows; the matching itself is options_logic.h (host-tested).

// ---------------------------------------------------------------- Search options
// An option of any page: where it is (its page and its row's id), its name in each language, and the names as they are
// compared
struct FindHit {
    std::string page, row, en, es;
    optlogic::Label key;
};
struct FindState {
    std::string query;  // what was typed and accepted
    std::vector<FindHit> hits;
    bool built = false;
} g_find;

// Every page of the menu, a section's first, then the pages under it by their order (those with nothing on them left out)
std::vector<std::string> find_pages() {
    std::vector<std::string> pages;
    for (int i = 0; i < section_count(); i++) {  // (heavenfall: the sections the column shows)
        pages.push_back(section_id(i));
        std::vector<const MenuPage*> under;
        for (const MenuPage& p : menu_pages())
            if (!strcmp(p.parent, section_id(i)) && (!p.shown || p.shown()) && page_live(p.id)) under.push_back(&p);
        std::stable_sort(under.begin(), under.end(), [](const MenuPage* a, const MenuPage* b) { return a->order < b->order; });
        for (const MenuPage* p : under) pages.push_back(p->id);
    }
    return pages;
}

// The index of every row a finger can pick or change: each page's rows made once in each language (the draft's language
// set for the moment), matched by page and row id. Made when Search opens, so what a page shows now is what it finds
void find_build() {
    g_find.hits.clear();
    const int language = s.draft.language;
    const std::vector<std::string> pages = find_pages();
    std::map<std::string, size_t> at;  // "page|row" -> its place in hits
    for (int lang : {1, 2}) {          // (1: English, 2: Spanish: spanish_for)
        s.draft.language = lang;
        for (const std::string& page : pages) {
            for (const Row& row : page_rows(page)) {
                if (row.header || row.note || row.grid || row.id == "reset" || row.title.empty()) continue;
                const std::string where = page + "|" + row.id;
                auto found = at.find(where);
                if (found == at.end()) {
                    if (lang != 1) continue;  // (a row only the Spanish pass has: its page changed meanwhile)
                    at[where] = g_find.hits.size();
                    g_find.hits.push_back({page, row.id, row.title, row.title, {}});
                } else if (lang == 2) {
                    g_find.hits[found->second].es = row.title;
                }
            }
        }
    }
    s.draft.language = language;
    for (FindHit& h : g_find.hits) h.key = {optlogic::fold(h.en), optlogic::fold(h.es)};
    g_find.built = true;
}

// A hit's name in the menu's language
const std::string& find_name(const FindHit& h) { return spanish() ? h.es : h.en; }

// Its page, open at its row: the section's tab, the page under it if it has one, the row picked (heavenfall: an id kept
// from before Heavenfall had its own section lands on its page, panel_sections.h)
void find_jump(const std::string& asked, const std::string& row) {
    const std::string page = sections::canonical(asked);
    const std::string section = optlogic::section_of(page);
    const int at = section_at(section);
    if (at >= 0) first_page(at);
    if (page != section) open_page(page);
    focus(row);
}

// What the words find, as rows under the text: at most kFindShown of them (a page and its row's name: a tap opens it)
constexpr size_t kFindShown = 80;
void find_result_rows(std::vector<Row>& r, const std::string& typed) {
    if (!g_find.built) find_build();
    if (optlogic::words(optlogic::fold(typed)).empty()) {
        note(r, "find.none", en_es("Type a word to find an option. English or Spanish, with or without accents.",
                                   "Escribe una palabra para buscar una opción. En inglés o en español, con o sin acentos."));
        return;
    }
    std::vector<optlogic::Label> keys;
    keys.reserve(g_find.hits.size());
    for (const FindHit& h : g_find.hits) keys.push_back(h.key);
    const std::vector<int> found = optlogic::search(keys, typed);
    if (found.empty()) {
        note(r, "find.none", en_es("No option has those words.", "Ninguna opción tiene esas palabras."));
        return;
    }
    for (size_t n = 0; n < found.size() && n < kFindShown; n++) {
        const FindHit& h = g_find.hits[found[n]];
        const std::string page = h.page, row = h.row;
        action(r, "find.hit." + std::to_string(n), find_name(h), [page, row]() { find_jump(page, row); });
        r.back().value = page_path(page);
    }
    if (found.size() > kFindShown)
        note(r, "find.more", en_es("More options match: type more of the name.", "Hay más opciones: escribe más del nombre."));
}

// The phone's keyboard up for the search text: the view shows what the text finds over it (View::Keyboard's keys are under
// the phone's own). A desktop's keyboard and a controller's keys show the keys, and the results after Accept
bool find_typing() {
#ifdef __ANDROID__
    if (s.view != View::Keyboard || s.keyboard.filter != KB_SEARCH || g_text_input != 2) return false;
    SDL_Window* w = text_window();
    return w && SDL_ScreenKeyboardShown(w);
#else
    return false;
#endif
}
void find_live_rows(std::vector<Row>& r) { find_result_rows(r, s.keyboard.buffer); }

// Types the search text: the keyboard view, the phone's keyboard up (a controller's player gets the view's keys)
void find_type() {
    open_keyboard(en_es("Search options", "Buscar opciones"), g_find.query, KB_SEARCH, 40, "", [](const std::string& typed, std::string&) {
        g_find.query = typed;
        return true;
    });
}
// The Search view's rows: the text (a tap types it) and what it finds
void find_rows(std::vector<Row>& r) {
    action(r, "find.text", en_es("Search", "Buscar"), []() { find_type(); });
    r.back().value = g_find.query.empty() ? std::string(en_es("Tap to type", "Toca para escribir")) : g_find.query;
    r.back().help = en_es("Finds the options whose names have the words you type, on every page, in English or in Spanish. A tap on one opens its page there.",
                          "Busca las opciones cuyo nombre tiene las palabras que escribas, en todas las páginas, en inglés o en español. Un toque en una abre su página en ese lugar.");
    find_result_rows(r, g_find.query);
}

// ---------------------------------------------------------------- Changed by you
// A row whose value is not the one it comes with: where it is, what it shows now, what it would show put back, and the
// entry (menu_entries' index) that makes it
struct Change {
    std::string page, row, title, value, def_value;
    size_t entry = 0;
};
struct ChangedCache {
    bool valid = false;
    Draft at;  // the draft the list was made for
    std::vector<Change> list;
} g_changed;
// (heavenfall) the list made again on its next use: the entries it names by their place changed (Mod Settings' pages)
void changed_forget() { g_changed.valid = false; }

// Every entry that can be reset puts the draft back as it comes; the rows it shows that differ from those of the draft
// as it comes are the changed ones. Not rows with no value of their own to put back (actions: the control profiles, the
// maps of a controller, the picture lists): they have no default, and an entry that comes only with those is not listed
std::vector<Change> compute_changes() {
    std::vector<Change> out;
    const Draft keep = s.draft;
    const std::vector<MenuEntry>& entries = menu_entries();
    for (const std::string& page : find_pages()) {
        std::vector<size_t> ids;
        for (size_t i = 0; i < entries.size(); i++)
            if (page == entries[i].page && entries[i].reset && entry_shown(entries[i])) ids.push_back(i);
        std::stable_sort(ids.begin(), ids.end(), [&](size_t a, size_t b) { return entries[a].order < entries[b].order; });
        for (size_t idx : ids) {
            const MenuEntry& e = entries[idx];
            e.reset();
            const Draft def = s.draft;
            s.draft = keep;
            if (def == keep) continue;
            std::vector<Row> now;
            e.rows(now);
            s.draft = def;
            std::vector<Row> was;
            e.rows(was);
            s.draft = keep;
            std::vector<optlogic::Value> a, b;
            std::vector<size_t> from;  // (a's place in now)
            auto comparable = [](const Row& row) { return !row.header && !row.note && (!row.action || row.field || row.choose); };
            for (size_t i = 0; i < now.size(); i++)
                if (comparable(now[i])) a.push_back({now[i].id, now[i].value, now[i].toggle}), from.push_back(i);
            for (const Row& row : was)
                if (comparable(row)) b.push_back({row.id, row.value, row.toggle});
            for (int k : optlogic::changed(a, b)) {
                const Row& row = now[from[k]];
                const auto same = std::find_if(b.begin(), b.end(), [&](const optlogic::Value& v) { return v.id == row.id; });
                out.push_back({page, row.id, row.title, row.value, same->value, idx});
            }
        }
    }
    s.draft = keep;
    return out;
}
const std::vector<Change>& changes() {
    if (!g_changed.valid || !(g_changed.at == s.draft)) {
        g_changed.list = compute_changes();
        g_changed.at = s.draft;
        g_changed.valid = true;
    }
    return g_changed.list;
}

// One row back to what it comes with. The row says how where it can (its draft field, or its choice, or its switch); the
// result is checked, and where it did not come out as the default shows, the whole entry goes back instead
void changed_reset_one(size_t n) {
    const std::vector<Change> list = changes();
    if (n >= list.size()) return;
    const Change c = list[n];
    const MenuEntry& e = menu_entries()[c.entry];
    const Draft keep = s.draft;
    e.reset();
    const Draft def = s.draft;
    s.draft = keep;
    auto row_of = [&](std::vector<Row>& rows) -> Row* {
        for (Row& row : rows)
            if (row.id == c.row) return &row;
        return nullptr;
    };
    std::vector<Row> now;
    e.rows(now);
    if (Row* row = row_of(now)) {
        const std::ptrdiff_t offset = row->field ? static_cast<const char*>(row->field) - reinterpret_cast<const char*>(&s.draft) : -1;
        if (row->field && offset >= 0 && static_cast<size_t>(offset) + sizeof(bool) <= sizeof(Draft)) {
            const char* from = reinterpret_cast<const char*>(&def) + offset;
            if (row->field_kind == 1) *static_cast<bool*>(row->field) = *reinterpret_cast<const bool*>(from);
            else if (row->field_kind == 2 && static_cast<size_t>(offset) + sizeof(int) <= sizeof(Draft))
                *static_cast<int*>(row->field) = *reinterpret_cast<const int*>(from);
            else if (row->field_kind == 3 && static_cast<size_t>(offset) + sizeof(std::string) <= sizeof(Draft))
                *static_cast<std::string*>(row->field) = *reinterpret_cast<const std::string*>(from);
        } else if (row->choose) {
            s.draft = def;
            std::vector<Row> was;
            e.rows(was);
            const Row* d = row_of(was);
            const int pick = d ? d->selected : -1;
            s.draft = keep;
            if (pick >= 0) row->choose(pick);
        } else if (row->toggle >= 0 && row->adjust) {
            s.draft = def;
            std::vector<Row> was;
            e.rows(was);
            const Row* d = row_of(was);
            const int want = d ? d->toggle : -1;
            s.draft = keep;
            if (want >= 0 && want != row->toggle) row->adjust(want ? 1 : -1);
        }
    }
    std::vector<Row> after;
    e.rows(after);
    const Row* done = row_of(after);
    if (!done || done->value != c.def_value) {  // (it did not come out as it comes: the entry's rows go back together)
        s.draft = keep;
        e.reset();
    }
    g_changed.valid = false;
    focus(n < changes().size() ? "chg.go." + std::to_string(n) : "changed.all");
}

// All of them: every entry that has a changed row goes back as it comes (reset_page, View::Reset with "*")
void changed_reset_all() {
    std::vector<size_t> done;
    for (const Change& c : changes())
        if (std::find(done.begin(), done.end(), c.entry) == done.end()) done.push_back(c.entry);
    for (size_t idx : done) menu_entries()[idx].reset();
    g_changed.valid = false;
}

void changed_rows(std::vector<Row>& r) {
    const std::vector<Change>& list = changes();
    if (list.empty()) {
        note(r, "changed.none", en_es("Nothing is changed: every option is as it comes.", "No has cambiado nada: todas las opciones están como vienen."));
        return;
    }
    action(r, "changed.all", en_es("All back to default", "Todo a como viene"), []() {
        s.reset_at = "*";
        push(View::Reset, "dialog.cancel");
    });
    r.back().help = en_es("Puts every option listed here back as it comes. Nothing changes until you save.",
                          "Devuelve todas las opciones de esta lista a como vienen. Nada cambia hasta que guardes.");
    std::string at;
    for (size_t n = 0; n < list.size(); n++) {
        const Change& c = list[n];
        if (c.page != at) {
            at = c.page;
            header(r, "chg.head." + c.page, page_path(c.page));
        }
        const std::string page = c.page, row = c.row;
        action(r, "chg.go." + std::to_string(n), c.title, [page, row]() { find_jump(page, row); });
        r.back().value = c.value;
        action(r, "chg.reset." + std::to_string(n), en_es("Back to default", "Volver a como viene"), [n]() { changed_reset_one(n); });
        r.back().value = c.def_value, r.back().arrow = false;
    }
    note(r, "changed.left", en_es("Not listed: control profiles, controller maps, the touch layout, mods and cheats and what is in the game folder; those have no default to go back to.",
                                  "No salen: los perfiles de controles, los mapas de mando, el diseño táctil, los mods y trucos y lo que hay en la carpeta del juego: no tienen un valor al que volver."));
}

// The two rows at the top of a section's page
void find_entry_rows(std::vector<Row>& r) {
    action(r, "find.open", en_es("Search options", "Buscar opciones"), []() {
        g_find.built = false;
        g_find.query.clear();
        push(View::Search, "find.text");
        if (!controls_real_pad()) find_type();  // (touch: the phone's keyboard at once)
    });
    r.back().help = en_es("Finds an option by its name, on every page.", "Encuentra una opción por su nombre, en todas las páginas.");
    action(r, "changed.open", en_es("Changed by you", "Cambiado por ti"), []() { push(View::Changed, "changed.all"); });
    r.back().help = en_es("Lists the options that are not as they come, each with a way back to its default.",
                          "Muestra las opciones que no están como vienen, cada una con un modo de volver a la suya.");
}

// Home's Options (g_options_only): the panel as the app's own screen, no game under it
// (what it leaves out is options_logic.h: hidden_row, hidden_page, hidden_entry; entry_shown, page_live and page_rows apply it)
