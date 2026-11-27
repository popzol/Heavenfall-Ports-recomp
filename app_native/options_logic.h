// The settings panel's search and "Changed by you" lists, the parts that are plain text and numbers (settings_find.inc
// uses them; app_native/tests/options_logic_test.cpp runs them on the host): folding a label so that case and accents do
// not matter, matching a typed query to the labels of every page's rows in both languages, and telling which rows of a
// page differ from the same rows with their options at the defaults. Header only, standard C++ only.
#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace optlogic {

// A label as it is compared: lower case, the Latin-1 letters with their accents taken off (á é í ó ú ü ñ ç and the rest of
// U+00C0..U+00FF; ß is "ss"), everything else as it is. Both languages' labels and the query go through it.
inline std::string fold(const std::string& utf8) {
    // U+00C0..U+00FF: the plain letter each stands for ("" keeps the character: the multiplication and division signs)
    static const char* const kLatin1[64] = {
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",    // C0-CF
        "d", "n", "o", "o", "o", "o", "o", "",  "o", "u", "u", "u", "u", "y", "th", "ss",  // D0-DF
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",    // E0-EF
        "d", "n", "o", "o", "o", "o", "o", "",  "o", "u", "u", "u", "u", "y", "th", "y"};  // F0-FF
    std::string out;
    out.reserve(utf8.size());
    for (std::size_t i = 0; i < utf8.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(utf8[i]);
        if (c < 0x80) {
            out += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        } else if (c == 0xC3 && i + 1 < utf8.size()) {  // U+00C0..U+00FF
            const unsigned char d = static_cast<unsigned char>(utf8[i + 1]);
            const char* plain = d >= 0x80 && d <= 0xBF ? kLatin1[d - 0x80] : "";
            if (*plain) {
                out += plain;
            } else {
                out += static_cast<char>(c);
                out += static_cast<char>(d);
            }
            ++i;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

// The words of a folded query (split at spaces); none for an empty one
inline std::vector<std::string> words(const std::string& folded) {
    std::vector<std::string> w;
    std::size_t at = 0;
    while (at < folded.size()) {
        while (at < folded.size() && folded[at] == ' ') ++at;
        std::size_t end = at;
        while (end < folded.size() && folded[end] != ' ') ++end;
        if (end > at) w.push_back(folded.substr(at, end - at));
        at = end;
    }
    return w;
}

// Every word of the (folded) query is somewhere in the (folded) label; an empty query matches all
inline bool matches(const std::string& label, const std::string& query) {
    for (const std::string& w : words(query))
        if (label.find(w) == std::string::npos) return false;
    return !label.empty() || words(query).empty();
}

// Every word of the query starts a word of the label
inline bool starts_words(const std::string& label, const std::string& query) {
    for (const std::string& w : words(query)) {
        bool found = false;
        for (std::size_t at = label.find(w); at != std::string::npos && !found; at = label.find(w, at + 1))
            found = at == 0 || label[at - 1] == ' ' || label[at - 1] == '/' || label[at - 1] == '-' || label[at - 1] == '(';
        if (!found) return false;
    }
    return true;
}

// A row's label in both languages, folded
struct Label {
    std::string en, es;
};

// The labels the (unfolded) query finds, as indices: those where the query's words start words first, then the others,
// each group in the list's order. Either language's label counts.
inline std::vector<int> search(const std::vector<Label>& labels, const std::string& typed) {
    const std::string query = fold(typed);
    std::vector<int> first, rest;
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const Label& l = labels[i];
        if (!matches(l.en, query) && !matches(l.es, query)) continue;
        const bool start = (matches(l.en, query) && starts_words(l.en, query)) || (matches(l.es, query) && starts_words(l.es, query));
        (start ? first : rest).push_back(static_cast<int>(i));
    }
    first.insert(first.end(), rest.begin(), rest.end());
    return first;
}

// A row as the page shows it: its id, its value's text and its switch (-1: not a switch)
struct Value {
    std::string id, value;
    int toggle;
};

// The rows of `now` whose id `def` has too, with another value or switch (indices into `now`). A row only one of them has
// is not a change: it comes with another row that is (a Gyro sensitivity row shows only while the gyro is on).
inline std::vector<int> changed(const std::vector<Value>& now, const std::vector<Value>& def) {
    std::vector<int> out;
    for (std::size_t i = 0; i < now.size(); ++i) {
        const auto it = std::find_if(def.begin(), def.end(), [&](const Value& d) { return d.id == now[i].id; });
        if (it != def.end() && (it->value != now[i].value || it->toggle != now[i].toggle)) out.push_back(static_cast<int>(i));
    }
    return out;
}

// The section a page belongs to: "graphics/screen" is in "graphics"
inline std::string section_of(const std::string& page) {
    return page.substr(0, page.find('/'));
}

// Whether `page` is `prefix` or a page under it
inline bool in_page(const std::string& page, const std::string& prefix) {
    return page.compare(0, prefix.size(), prefix) == 0 && (page.size() == prefix.size() || page[prefix.size()] == '/');
}


// ---------------------------------------------------------------- Home's Options (no game under the panel)
// What the panel leaves out while it is the app's Options from Home (no game runs): everything that talks to the running
// game, the rooms and the chat, restarts the app through Phoenix (which would end the options' own process), or edits
// the touch layout over the game. The ids are the panel's (settings_panel.cpp); a host test reads that file and fails
// on an id it no longer has.
//   rows: the row's id on its page
//   pages: a page and the pages under it
//   entries: an entry's page and its order (its rows go together)
inline const std::vector<std::string>& hidden_row_ids() {
    static const std::vector<std::string> ids = {"touch.edit", "restart", "exit", "back.game", "driver.restart", "mods.restart", "hf.restart", "save.folder", "save.import"};  // (hf.restart: heavenfall A16)
    return ids;
}
inline const std::vector<std::string>& hidden_page_ids() {
    static const std::vector<std::string> ids = {"multiplayer/hubs",   "multiplayer/hubhost",   "multiplayer/join",  "multiplayer/host",
                                                 "multiplayer/room",   "multiplayer/chat",      "multiplayer/friends", "multiplayer/crossplay",
                                                 "multiplayer/guide",  "mods/cheats",           "system/code"};
    return ids;
}
struct EntryAt {
    const char* page;
    int order;
};
inline const std::vector<EntryAt>& hidden_entry_ats() {
    static const std::vector<EntryAt> at = {{"multiplayer", 10}, {"multiplayer", 27}, {"multiplayer", 40}};
    return at;
}
inline bool hidden_row(const std::string& id) {
    const auto& ids = hidden_row_ids();
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}
inline bool hidden_page(const std::string& page) {
    for (const std::string& p : hidden_page_ids())
        if (in_page(page, p)) return true;
    return false;
}
inline bool hidden_entry(const std::string& page, int order) {
    for (const EntryAt& e : hidden_entry_ats())
        if (page == e.page && order == e.order) return true;
    return hidden_page(page);
}

}  // namespace optlogic
