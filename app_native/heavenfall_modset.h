// Mod Settings in the app (the settings panel's Mods & Cheats > Heavenfall > Mod Settings): the rows of the game's Mod
// Settings (START menu, third page), read from the rows file Heavenfall's mod carries, and the app's two files beside the
// save. Plain C++17 with no SDL, Android or runtime so a host test builds it (tests/heavenfall_modset_test.cpp); the game's
// side is heavenfall_modset_live.cpp. The formats are Heavenfall's docs/install/android_app.md, "Mod Settings in the app".
//
//   <mod>/mod_settings_rows.json   the rows (Heavenfall's core/interface/mod_settings/app_rows.py): groups, rows, values
//                                  in English and Spanish, where the save zone keeps each choice, the mailbox's address
//   <extdata>/<id>/user/hfmodreq   the app's requests, 132 bytes: each row changed, its value and the serial it was
//                                  asked at (the game applies each to every character once: the zone's byte the
//                                  rows file names, `mark`: 36 in version 1, 9 in version 2)
//   <extdata>/<id>/user/hfmodset   the last character played: its 48-byte save zone, 60 bytes
//
// The page shows the zone (the character in play, else hfmodset's) with the requests it has not seen yet over it; a save
// gives every row changed the next serial. The app never writes the save: the game's code applies the requests.
#pragma once

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include <sys/stat.h>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace hfms {

inline constexpr const char* kRowsFile = "mod_settings_rows.json";
inline constexpr const char* kRequestFile = "hfmodreq";
inline constexpr const char* kSnapshotFile = "hfmodset";
inline constexpr const char* kRowsFormat = "heavenfall.mod_settings_rows";
// heavenfall: version 2 (Heavenfall's wide options and B235): a wide option's `high` half, the zone's mark in byte 9, the
// mailbox's `screens` byte after the app's part; version 1 sets are still read
inline constexpr int kRowsVersionFirst = 1, kRowsVersion = 2;
inline constexpr int kOptions = 52, kWheel = 6, kSlots = kOptions + kWheel;  // a slot: option n, or the wheel's field 52 + f
inline constexpr int kZone = 48;
inline constexpr int kMaxValues = 15;  // a choice's place + 1 fits half a byte
inline constexpr int kMaxWideValues = 254;  // a wide option's place + 1 takes two halves (Heavenfall's MAX_WIDE_VALUES)
// the game's mailbox (Heavenfall's mod_mailbox.h struct mod_mailbox)
inline constexpr uint32_t kMailboxMagic = 0x424D4648u;  // "HFMB"
inline constexpr int kMailboxVersion = 1, kMailboxZoneAt = 8, kMailboxAskedAt = 56;
inline constexpr int kMailboxFrameAt = 6;  // the game's frame counter: another value at every read (B906)
inline constexpr int kMailboxWheelAt = 7;  // 1 the mod has the item wheel (mod_mailbox.h)
// its size: 176 in a version 1 set, 180 in a version 2 set (the game's `screens` byte at 176, after the app's part)
inline constexpr int kMailboxSizeV1 = 176, kMailboxSize = 180, kMailboxScreensAt = 176;
inline constexpr int kMailboxTable = kMailboxScreensAt - kMailboxAskedAt;  // the app's part: asked, serial, version, pad, codes, ats
// heavenfall (B366): what the app shows of the top screen, for Heavenfall's HUD Layout editor (its mod_mailbox.h struct
// hud_view), at the rows file's `hud_view` address: two rectangles of int16 (left, top, right, bottom)
inline constexpr int kHudViewSize = 16;
// heavenfall: the HUD editor's map piece is Heavenfall's HUD Layout minimap (its mod_mailbox.h struct hud_request), at the
// rows file's `hud_request` address: the app's part (serial, element, percent, 0, dx, dy), then the game's (applied,
// shown, percent, installed, dx, dy, the box drawn: int16 left, top, right, bottom)
inline constexpr int kHudRequestSize = 24, kHudAskSize = 8, kHudElements = 8;
// B900: its byte 3 (`wide_menus`), 1 each frame: this app shows menus at the sides of its wider picture, whole and with
// their previews. Without it the mod leaves them in the middle, as for the apps before 1.3.0
inline constexpr int kHudWideAt = 3;
// the app's files
inline constexpr int kFileVersion = 1, kRequestSize = 132, kSnapshotSize = 60;
inline constexpr size_t kRowsMax = 1u << 20;  // a rows file past this is not one

// ---------------------------------------------------------------- CRC-32 (zlib's: the same as Python's zlib.crc32)
inline uint32_t crc32(const uint8_t* data, size_t size) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < size; i++) {
        c ^= data[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
inline void put32(uint8_t* at, uint32_t v) {
    for (int i = 0; i < 4; i++) at[i] = static_cast<uint8_t>(v >> (8 * i));
}
inline uint32_t get32(const uint8_t* at) {
    return static_cast<uint32_t>(at[0]) | static_cast<uint32_t>(at[1]) << 8 | static_cast<uint32_t>(at[2]) << 16 |
           static_cast<uint32_t>(at[3]) << 24;
}

// ---------------------------------------------------------------- a small JSON reader (objects, arrays, strings, numbers)
struct Json {
    enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
    bool boolean = false;
    double number = 0;
    std::string text;
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> fields;
    const Json* get(const char* key) const {
        if (kind != Object) return nullptr;
        for (const auto& [name, value] : fields)
            if (name == key) return &value;
        return nullptr;
    }
};

class JsonReader {
   public:
    explicit JsonReader(const std::string& text) : s_(text) {}
    bool read(Json* out) {
        if (!value(out, 0)) return false;
        space();
        return at_ == s_.size();
    }

   private:
    const std::string& s_;
    size_t at_ = 0;
    void space() {
        while (at_ < s_.size() && (s_[at_] == ' ' || s_[at_] == '\t' || s_[at_] == '\n' || s_[at_] == '\r')) at_++;
    }
    bool literal(const char* word) {
        const size_t n = std::strlen(word);
        if (s_.compare(at_, n, word) != 0) return false;
        at_ += n;
        return true;
    }
    static void utf8(std::string& out, uint32_t c) {
        if (c < 0x80) {
            out += static_cast<char>(c);
        } else if (c < 0x800) {
            out += static_cast<char>(0xC0 | (c >> 6)), out += static_cast<char>(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out += static_cast<char>(0xE0 | (c >> 12)), out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (c >> 18)), out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F)), out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    bool hex4(uint32_t* out) {
        if (at_ + 4 > s_.size()) return false;
        uint32_t v = 0;
        for (int i = 0; i < 4; i++) {
            const char c = s_[at_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
            else return false;
        }
        *out = v;
        return true;
    }
    bool string(std::string* out) {
        if (at_ >= s_.size() || s_[at_] != '"') return false;
        at_++;
        out->clear();
        while (at_ < s_.size()) {
            const char c = s_[at_++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20) return false;
            if (c != '\\') {
                *out += c;
                continue;
            }
            if (at_ >= s_.size()) return false;
            const char e = s_[at_++];
            switch (e) {
                case '"': *out += '"'; break;
                case '\\': *out += '\\'; break;
                case '/': *out += '/'; break;
                case 'b': *out += '\b'; break;
                case 'f': *out += '\f'; break;
                case 'n': *out += '\n'; break;
                case 'r': *out += '\r'; break;
                case 't': *out += '\t'; break;
                case 'u': {
                    uint32_t c1;
                    if (!hex4(&c1)) return false;
                    if (c1 >= 0xD800 && c1 < 0xDC00) {  // a pair
                        uint32_t c2;
                        if (!literal("\\u") || !hex4(&c2) || c2 < 0xDC00 || c2 >= 0xE000) return false;
                        c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                    }
                    utf8(*out, c1);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }
    bool value(Json* out, int depth) {
        if (depth > 32) return false;
        space();
        if (at_ >= s_.size()) return false;
        const char c = s_[at_];
        if (c == '{') {
            out->kind = Json::Object;
            at_++;
            space();
            if (at_ < s_.size() && s_[at_] == '}') return at_++, true;
            while (true) {
                std::string key;
                space();
                if (!string(&key)) return false;
                space();
                if (at_ >= s_.size() || s_[at_++] != ':') return false;
                Json v;
                if (!value(&v, depth + 1)) return false;
                out->fields.emplace_back(std::move(key), std::move(v));
                space();
                if (at_ >= s_.size()) return false;
                if (s_[at_] == ',') { at_++; continue; }
                if (s_[at_] == '}') return at_++, true;
                return false;
            }
        }
        if (c == '[') {
            out->kind = Json::Array;
            at_++;
            space();
            if (at_ < s_.size() && s_[at_] == ']') return at_++, true;
            while (true) {
                Json v;
                if (!value(&v, depth + 1)) return false;
                out->items.push_back(std::move(v));
                space();
                if (at_ >= s_.size()) return false;
                if (s_[at_] == ',') { at_++; continue; }
                if (s_[at_] == ']') return at_++, true;
                return false;
            }
        }
        if (c == '"') return out->kind = Json::String, string(&out->text);
        if (literal("true")) return out->kind = Json::Bool, out->boolean = true, true;
        if (literal("false")) return out->kind = Json::Bool, out->boolean = false, true;
        if (literal("null")) return out->kind = Json::Null, true;
        const size_t from = at_;
        while (at_ < s_.size() && (std::strchr("+-0123456789.eE", s_[at_]) != nullptr)) at_++;
        if (at_ == from) return false;
        const std::string number = s_.substr(from, at_ - from);
        char* end = nullptr;
        out->kind = Json::Number;
        out->number = std::strtod(number.c_str(), &end);
        return end != nullptr && *end == 0;
    }
};

// ---------------------------------------------------------------- the rows
struct Text {
    std::string en, es;
    const std::string& in(bool spanish) const { return spanish && !es.empty() ? es : en; }
};
// Where a character keeps a choice: (zone[byte] >> shift) & mask is the code kept, codes[place] each value's; a wide
// option's code has its high four bits in another half (high_byte, high_shift; -1: none)
struct Place {
    int byte = 0, shift = 0, mask = 0;
    int high_byte = -1, high_shift = 0;
    std::vector<int> codes;
};
// An option's row, or one of the wheel's fields: what the page can change
struct Item {
    int slot = -1;  // the option's number, or kOptions + the wheel's field
    std::string id;
    Text name, help;
    std::vector<Text> values;
    int def = 0;  // the place a character with no choice has
    Place zone;
    std::vector<std::string> needs;  // the app's switches it shows with (heavenfall_options.json keys)
};
struct Node {
    enum Kind { List, Option, Wheel } kind = List;
    std::string id;
    Text name, help, help_off, note;
    std::vector<std::string> needs, help_needs;
    std::vector<Node> rows;   // a list's
    Item item;                // an option's
    std::vector<Item> fields; // the wheel's
};
struct Rows {
    bool ok = false;
    std::string error;
    uint32_t signature = 0;
    Text title, help, shown_from, shown_none;
    std::string zone_magic;
    int zone_version = 0, mark = 36;
    uint32_t mailbox = 0;
    int mailbox_size = kMailboxSizeV1;
    int screens_at = -1, hire_menu_bit = 0;  // the game's `screens` byte (B235; -1: a version 1 set has none)
    uint32_t hud_view = 0;                   // where HUD Layout's editor reads what the app shows (B366; 0: none)
    uint32_t hud_request = 0;                // where the HUD editor's map piece asks for HUD Layout's minimap (0: none)
    int hud_minimap = 0, hud_exact = 0;      // ... the minimap's number there, and the bit of a move kept as asked
    std::vector<Node> rows;
    // every option row and wheel field, by slot (nullptr: none)
    std::array<const Item*, kSlots> by_slot{};
    void index() {
        by_slot.fill(nullptr);
        std::vector<const Node*> todo;
        for (const Node& n : rows) todo.push_back(&n);
        while (!todo.empty()) {
            const Node* n = todo.back();
            todo.pop_back();
            if (n->kind == Node::List)
                for (const Node& inner : n->rows) todo.push_back(&inner);
            else if (n->kind == Node::Option)
                by_slot[n->item.slot] = &n->item;
            else
                for (const Item& f : n->fields) by_slot[f.slot] = &f;
        }
    }
};

namespace detail {
inline bool whole(const Json* j, long long low, long long high, long long* out) {
    if (!j || j->kind != Json::Number) return false;
    const double v = j->number;
    if (v != static_cast<double>(static_cast<long long>(v)) || v < static_cast<double>(low) || v > static_cast<double>(high))
        return false;
    *out = static_cast<long long>(v);
    return true;
}
inline bool text(const Json* j, Text* out, bool optional = false) {
    if (!j) return optional;
    const Json *en = j->get("en"), *es = j->get("es");
    if (!en || !es || en->kind != Json::String || es->kind != Json::String || en->text.empty() || en->text.size() > 2000 ||
        es->text.size() > 2000)
        return false;
    out->en = en->text, out->es = es->text;
    return true;
}
inline bool names(const Json* j, std::vector<std::string>* out) {
    if (!j) return true;
    if (j->kind != Json::Array || j->items.size() > 4) return false;
    for (const Json& n : j->items) {
        if (n.kind != Json::String || n.text.empty() || n.text.size() > 40) return false;
        out->push_back(n.text);
    }
    return true;
}
inline bool place(const Json* j, size_t values, Place* out) {
    long long byte, shift, mask;
    if (!j || !whole(j->get("byte"), 0, kZone - 1, &byte) || !whole(j->get("shift"), 0, 7, &shift) ||
        !whole(j->get("mask"), 1, 15, &mask))
        return false;
    const Json* codes = j->get("codes");
    if (!codes || codes->kind != Json::Array || codes->items.size() != values) return false;
    out->byte = static_cast<int>(byte), out->shift = static_cast<int>(shift), out->mask = static_cast<int>(mask);
    long long top = mask;
    if (const Json* high = j->get("high")) {  // a wide option (Heavenfall's mod_options.wide_options)
        long long hb, hs;
        if (mask != 15 || !whole(high->get("byte"), 0, kZone - 1, &hb) || !whole(high->get("shift"), 0, 4, &hs) ||
            (hs != 0 && hs != 4))
            return false;
        out->high_byte = static_cast<int>(hb), out->high_shift = static_cast<int>(hs);
        top = kMaxWideValues;
    } else if (values > static_cast<size_t>(kMaxValues)) {
        return false;
    }
    for (const Json& c : codes->items) {
        long long code;
        if (!whole(&c, 1, top, &code)) return false;
        for (int seen : out->codes)
            if (seen == code) return false;
        out->codes.push_back(static_cast<int>(code));
    }
    return true;
}
inline bool item(const Json& j, int slot, Item* out) {
    const Json* values = j.get("values");
    long long def;
    const Json* id = j.get("id");
    if (!id || id->kind != Json::String || id->text.empty() || !text(j.get("name"), &out->name) ||
        !text(j.get("help"), &out->help, true) || !values || values->kind != Json::Array || values->items.empty() ||
        values->items.size() > static_cast<size_t>(kMaxWideValues))
        return false;
    for (const Json& v : values->items) {
        Text t;
        if (!text(&v, &t)) return false;
        out->values.push_back(t);
    }
    if (!whole(j.get("default"), 0, static_cast<long long>(out->values.size()) - 1, &def)) return false;
    out->slot = slot, out->id = id->text, out->def = static_cast<int>(def);
    return place(j.get("zone"), out->values.size(), &out->zone) && names(j.get("needs"), &out->needs);
}
inline bool node(const Json& j, int depth, Node* out, std::array<bool, kSlots>& seen) {
    const Json* kind = j.get("kind");
    if (!kind || kind->kind != Json::String || depth > 4) return false;
    if (kind->text == "list") {
        out->kind = Node::List;
        const Json* rows = j.get("rows");
        if (!text(j.get("name"), &out->name) || !text(j.get("help"), &out->help, true) ||
            !text(j.get("help_off"), &out->help_off, true) || !names(j.get("help_needs"), &out->help_needs) || !rows ||
            rows->kind != Json::Array || rows->items.empty() || rows->items.size() > 40)
            return false;
        for (const Json& r : rows->items) {
            Node inner;
            if (!node(r, depth + 1, &inner, seen)) return false;
            out->rows.push_back(std::move(inner));
        }
        return true;
    }
    if (kind->text == "option") {
        long long number;
        out->kind = Node::Option;
        if (!whole(j.get("option"), 0, kOptions - 1, &number) || seen[number] || !item(j, static_cast<int>(number), &out->item))
            return false;
        seen[number] = true;
        out->id = out->item.id, out->name = out->item.name, out->needs = out->item.needs;
        return true;
    }
    if (kind->text == "wheel") {
        out->kind = Node::Wheel;
        const Json *fields = j.get("fields"), *id = j.get("id");
        if (!id || id->kind != Json::String || !text(j.get("name"), &out->name) || !text(j.get("help"), &out->help, true) ||
            !text(j.get("note"), &out->note, true) || !names(j.get("needs"), &out->needs) || !fields ||
            fields->kind != Json::Array || fields->items.empty() || fields->items.size() > static_cast<size_t>(kWheel))
            return false;
        out->id = id->text;
        for (const Json& f : fields->items) {
            long long field;
            Item it;
            if (!whole(f.get("field"), 0, kWheel - 1, &field) || seen[kOptions + field] ||
                !item(f, kOptions + static_cast<int>(field), &it))
                return false;
            seen[kOptions + field] = true;
            it.needs = out->needs;
            out->fields.push_back(std::move(it));
        }
        return true;
    }
    return false;
}
}  // namespace detail

// The rows of the file's text: ok false (with why) for any text that is not a rows file this app reads whole and right
inline Rows parse_rows(const std::string& text) {
    Rows r;
    Json j;
    auto fail = [&](const char* why) {
        Rows bad;
        bad.error = why;
        return bad;
    };
    if (text.size() > kRowsMax || !JsonReader(text).read(&j) || j.kind != Json::Object) return fail("not JSON");
    const Json* format = j.get("format");
    long long version, signature, address, size, magic, mbox_version, zone_at, asked_at, options, wheel, zsize, zversion, mark;
    if (!format || format->kind != Json::String || format->text != kRowsFormat ||
        !detail::whole(j.get("version"), kRowsVersionFirst, kRowsVersion, &version))
        return fail("another format or version");
    if (!detail::whole(j.get("signature"), 0, 0xFFFFFFFFll, &signature)) return fail("no signature");
    const Json *mailbox = j.get("mailbox"), *zone = j.get("zone"), *rows = j.get("rows");
    if (!mailbox || !detail::whole(mailbox->get("address"), 0x100000, 0x0FFFFFFF, &address) ||
        !detail::whole(mailbox->get("size"), version == 1 ? kMailboxSizeV1 : kMailboxSize,
                       version == 1 ? kMailboxSizeV1 : kMailboxSize, &size) ||
        !detail::whole(mailbox->get("magic"), kMailboxMagic, kMailboxMagic, &magic) ||
        !detail::whole(mailbox->get("version"), kMailboxVersion, kMailboxVersion, &mbox_version) ||
        !detail::whole(mailbox->get("zone_at"), kMailboxZoneAt, kMailboxZoneAt, &zone_at) ||
        !detail::whole(mailbox->get("asked_at"), kMailboxAskedAt, kMailboxAskedAt, &asked_at) ||
        !detail::whole(mailbox->get("options"), kOptions, kOptions, &options) ||
        !detail::whole(mailbox->get("wheel"), kWheel, kWheel, &wheel) || (address & 3) != 0)
        return fail("another mailbox");
    long long screens_at = -1, hire_bit = 0;
    if (version >= 2) {  // the game's `screens` byte, after the app's part (B235)
        const Json* screens = mailbox->get("screens");
        if (!detail::whole(mailbox->get("screens_at"), kMailboxScreensAt, kMailboxScreensAt, &screens_at) || !screens ||
            !detail::whole(screens->get("hire_menu"), 1, 128, &hire_bit) || (hire_bit & (hire_bit - 1)) != 0)
            return fail("another mailbox");
    }
    const Json* zmagic = zone ? zone->get("magic") : nullptr;
    if (!zone || !detail::whole(zone->get("size"), kZone, kZone, &zsize) || !zmagic || zmagic->kind != Json::String ||
        zmagic->text.size() != 4 || !detail::whole(zone->get("version"), 1, 0xFFFF, &zversion) ||
        !detail::whole(zone->get("mark"), 6, kZone - 1, &mark))
        return fail("another save zone");
    if (!detail::text(j.get("title"), &r.title) || !detail::text(j.get("help"), &r.help, true) ||
        !detail::text(j.get("shown_from"), &r.shown_from, true) || !detail::text(j.get("shown_none"), &r.shown_none, true))
        return fail("a text is missing");
    if (!rows || rows->kind != Json::Array || rows->items.empty() || rows->items.size() > 40) return fail("no rows");
    std::array<bool, kSlots> seen{};
    for (const Json& row : rows->items) {
        Node n;
        if (!detail::node(row, 0, &n, seen)) return fail("a row is wrong");
        r.rows.push_back(std::move(n));
    }
    r.signature = static_cast<uint32_t>(signature), r.mailbox = static_cast<uint32_t>(address);
    r.zone_magic = zmagic->text, r.zone_version = static_cast<int>(zversion), r.mark = static_cast<int>(mark);
    r.mailbox_size = static_cast<int>(size);
    r.screens_at = static_cast<int>(screens_at), r.hire_menu_bit = static_cast<int>(hire_bit);
    // B366: optional, and never a reason to refuse the file (a set made before it has none)
    long long view_at = 0, view_size = 0;
    if (const Json* view = j.get("hud_view");
        view && detail::whole(view->get("address"), 0x100000, 0x0FFFFFFF, &view_at) &&
        detail::whole(view->get("size"), kHudViewSize, kHudViewSize, &view_size) && (view_at & 3) == 0)
        r.hud_view = static_cast<uint32_t>(view_at);
    // heavenfall: the HUD editor's map piece (HUD Layout's minimap): optional as hud_view; the minimap's number is one of
    // HUD Layout's 8 elements, the exact bit one bit past them
    long long ask_at = 0, ask_size = 0, minimap = 0, exact = 0;
    if (const Json* ask = j.get("hud_request");
        ask && detail::whole(ask->get("address"), 0x100000, 0x0FFFFFFF, &ask_at) &&
        detail::whole(ask->get("size"), kHudRequestSize, kHudRequestSize, &ask_size) && (ask_at & 3) == 0 &&
        detail::whole(ask->get("minimap"), 0, kHudElements - 1, &minimap) &&
        detail::whole(ask->get("exact"), kHudElements, 128, &exact) && (exact & (exact - 1)) == 0)
        r.hud_request = static_cast<uint32_t>(ask_at), r.hud_minimap = static_cast<int>(minimap),
        r.hud_exact = static_cast<int>(exact);
    r.ok = true;
    r.index();
    return r;
}

// ---------------------------------------------------------------- a character's save zone
inline bool zone_ours(const Rows& r, const uint8_t* zone) {
    return zone && std::memcmp(zone, r.zone_magic.data(), 4) == 0 &&
           (zone[4] | zone[5] << 8) == r.zone_version;
}
// The place the zone keeps for `item` (-1: no choice, or a zone that is not the mod's)
inline int zone_place(const Rows& r, const Item& item, const uint8_t* zone) {
    if (!zone_ours(r, zone)) return -1;
    int code = (zone[item.zone.byte] >> item.zone.shift) & item.zone.mask;
    if (item.zone.high_byte >= 0) code |= ((zone[item.zone.high_byte] >> item.zone.high_shift) & 0xF) << 4;
    for (size_t p = 0; p < item.zone.codes.size(); p++)
        if (item.zone.codes[p] == code) return static_cast<int>(p);
    return -1;
}
// The newest serial of the app's requests the zone has had (0: none, or a zone that is not the mod's)
inline int zone_mark(const Rows& r, const uint8_t* zone) { return zone_ours(r, zone) ? zone[r.mark] : 0; }

// B235: the game state's `menu` with the mod's own screens: in a town Heavenfall's Hunters for Hire menu holds the hunter
// still while the game's tests see no menu (the lobby's busy byte stays 0), so the app counts it as one there
inline int menu_with_screens(int menu, bool in_town, bool hire_menu) { return in_town && hire_menu ? 1 : menu; }

// ---------------------------------------------------------------- the requests
struct Requests {
    int serial = 0;  // the newest (1-255; 0: none)
    uint32_t signature = 0;
    std::array<uint8_t, kSlots> code{}, at{};  // the place + 1 asked (0: none), the serial it was asked at
    bool operator==(const Requests& o) const {
        return serial == o.serial && signature == o.signature && code == o.code && at == o.at;
    }
    bool operator!=(const Requests& o) const { return !(*this == o); }
};
inline int next_serial(int serial) { return serial >= 255 || serial < 1 ? 1 : serial + 1; }
// A request asked at `at` is one a zone marked `mark` has not seen (the game's rule: mod_options.c asked_since)
inline bool asked_since(int at, int mark, int newest) {
    if (at == 0) return false;
    const int step = (at - mark) & 0xFF;
    return mark == 0 || (step != 0 && step <= ((newest - mark) & 0xFF));
}

// hfmodreq: "HFMR", the version, the newest serial, 0, 0, the rows' signature, the options' places + 1 and serials, the
// wheel's, a CRC-32 of the 128 bytes before it
inline std::vector<uint8_t> request_bytes(const Requests& q) {
    std::vector<uint8_t> b(kRequestSize, 0);
    std::memcpy(b.data(), "HFMR", 4);
    b[4] = kFileVersion, b[5] = static_cast<uint8_t>(q.serial);
    put32(&b[8], q.signature);
    for (int i = 0; i < kOptions; i++) b[12 + i] = q.code[i], b[64 + i] = q.at[i];
    for (int f = 0; f < kWheel; f++) b[116 + f] = q.code[kOptions + f], b[122 + f] = q.at[kOptions + f];
    put32(&b[128], crc32(b.data(), 128));
    return b;
}
// The requests of a file's bytes, made for the rows of `signature`; false (and none) for any other bytes
inline bool parse_requests(const uint8_t* b, size_t size, uint32_t signature, Requests* out) {
    *out = Requests();
    out->signature = signature;
    if (!b || size != static_cast<size_t>(kRequestSize) || std::memcmp(b, "HFMR", 4) != 0 || b[4] != kFileVersion ||
        b[6] != 0 || b[7] != 0 || get32(&b[128]) != crc32(b, 128) || get32(&b[8]) != signature)
        return false;
    Requests q;
    q.serial = b[5], q.signature = signature;
    for (int i = 0; i < kOptions; i++) q.code[i] = b[12 + i], q.at[i] = b[64 + i];
    for (int f = 0; f < kWheel; f++) q.code[kOptions + f] = b[116 + f], q.at[kOptions + f] = b[122 + f];
    for (int s = 0; s < kSlots; s++)
        if ((q.code[s] == 0) != (q.at[s] == 0) || q.code[s] > kMaxWideValues) return false;
    if (q.serial == 0) {
        for (int s = 0; s < kSlots; s++)
            if (q.code[s]) return false;
    }
    *out = q;
    return true;
}
// Whether two reads of the mailbox hold the same from the game (its magic, version, character, wheel and zone), whatever
// its frame counter says: with it no two reads agreed, and the app never had the character's choices (B906)
inline bool same_game_part(const uint8_t* a, const uint8_t* b) {
    constexpr int after = kMailboxFrameAt + 1;
    return std::memcmp(a, b, kMailboxFrameAt) == 0 && std::memcmp(a + after, b + after, kMailboxAskedAt - after) == 0;
}
// The app's part of the mailbox (from kMailboxAskedAt): its mark, the serial, the version, the codes and the serials
inline std::array<uint8_t, kMailboxTable> mailbox_table(const Requests& q) {
    std::array<uint8_t, kMailboxTable> t{};
    t[0] = q.serial ? 1 : 0, t[1] = static_cast<uint8_t>(q.serial), t[2] = kMailboxVersion;
    for (int i = 0; i < kOptions; i++) t[4 + i] = q.code[i], t[4 + kOptions + i] = q.at[i];
    for (int f = 0; f < kWheel; f++) t[4 + 2 * kOptions + f] = q.code[kOptions + f], t[4 + 2 * kOptions + kWheel + f] = q.at[kOptions + f];
    return t;
}

// B366: what the app shows of the top screen, as Heavenfall's hud_view holds it. `left`, `right`: the part of the top
// screen's picture shown, in the console's 400 x 240 pixels (wider with the wide render); the map is drawn moved by
// (map_dx, map_dy) and at `map_scale` about (anchor_x, anchor_y), so the same picture in the map's own pixels is that
// move and size taken back. HUD Layout keeps the minimap inside the second rectangle and its other elements (which the
// app leaves where the game draws them) inside the first.
inline std::array<uint8_t, kHudViewSize> hud_view(float left, float right, float map_dx, float map_dy, float map_scale,
                                                  float anchor_x, float anchor_y) {
    const float k = map_scale > 0.01f ? map_scale : 1.0f;
    auto back_x = [&](float x) { return anchor_x + (x - anchor_x - map_dx) / k; };
    auto back_y = [&](float y) { return anchor_y + (y - anchor_y - map_dy) / k; };
    const float picture[8] = {left, 0.0f, right, 240.0f, back_x(left), back_y(0.0f), back_x(right), back_y(240.0f)};
    std::array<uint8_t, kHudViewSize> out{};
    for (int i = 0; i < 8; i++) {
        const float v = picture[i] < -32000.0f ? -32000.0f : picture[i] > 32000.0f ? 32000.0f : picture[i];
        const uint16_t u = static_cast<uint16_t>(static_cast<int16_t>(v < 0.0f ? v - 0.5f : v + 0.5f));
        out[2 * i] = static_cast<uint8_t>(u), out[2 * i + 1] = static_cast<uint8_t>(u >> 8);
    }
    return out;
}

// heavenfall: the HUD editor's map piece. What the app asks of HUD Layout's minimap, and what the game says it has (its
// part of hud_request, written at each of its frames: Heavenfall's hud_elements.c app_request)
struct HudAsk {
    int percent = 0;     // its size: 0 the installed one, else the game takes the nearest of HUD Layout's sizes
    int dx = 0, dy = 0;  // its move from the installed place, top-screen pixels right and down
    bool exact = false;  // the move as asked (Cancel puts a choice back as it was), else the game keeps it in the picture
};
struct HudNow {
    int applied = 0;          // the last request the game saw
    bool shown = false;       // in a quest, with HUD Layout's minimap: the editor offers its piece
    int percent = 0;          // its size now (the installed one's too)
    bool installed = false;   // ... the installed one
    int dx = 0, dy = 0;       // its choice's move
    float box[4] = {};        // where it is drawn: left, top, right, bottom in its own top-screen pixels
};
inline int16_t hud_short(int v) { return static_cast<int16_t>(v < -32768 ? -32768 : v > 32767 ? 32767 : v); }
// The app's part: the request `serial` for the element `element` (`exact_bit`: the rows file's bit of a move as asked)
inline std::array<uint8_t, kHudAskSize> hud_ask_bytes(int serial, int element, int exact_bit, const HudAsk& a) {
    std::array<uint8_t, kHudAskSize> b{};
    b[0] = static_cast<uint8_t>(serial), b[1] = static_cast<uint8_t>(element | (a.exact ? exact_bit : 0));
    b[2] = static_cast<uint8_t>(a.percent < 0 ? 0 : a.percent > 255 ? 255 : a.percent);
    b[kHudWideAt] = 1;
    const uint16_t x = static_cast<uint16_t>(hud_short(a.dx)), y = static_cast<uint16_t>(hud_short(a.dy));
    b[4] = static_cast<uint8_t>(x), b[5] = static_cast<uint8_t>(x >> 8);
    b[6] = static_cast<uint8_t>(y), b[7] = static_cast<uint8_t>(y >> 8);
    return b;
}
// The game's part (its 16 bytes)
inline HudNow hud_now(const uint8_t* g) {
    auto s16 = [g](int at) { return static_cast<int>(static_cast<int16_t>(g[at] | g[at + 1] << 8)); };
    HudNow n;
    n.applied = g[0], n.shown = g[1] == 1, n.percent = g[2], n.installed = g[3] == 1;
    n.dx = s16(4), n.dy = s16(6);
    for (int i = 0; i < 4; i++) n.box[i] = static_cast<float>(s16(8 + 2 * i));
    return n;
}
// The request that leaves the minimap as the game has it (the installed size asked as such)
inline HudAsk hud_ask_of(const HudNow& n) {
    HudAsk a;
    a.percent = n.installed ? 0 : n.percent, a.dx = n.dx, a.dy = n.dy;
    return a;
}
// A new request's serial: after the app's last (1-255), never the one the game saw last (it would not be applied)
inline int hud_next_serial(int last, int applied) {
    int s = next_serial(last);
    return s == applied ? next_serial(s) : s;
}
// Where the piece is: the game's box, with a request it has not applied yet (`pending`) put on it - moved by what it adds
// to the move, sized about its top right corner (the place the game sizes the minimap about); the installed size, which
// the app does not know, waits for the game
inline std::array<float, 4> hud_box(const HudNow& n, const HudAsk* pending) {
    std::array<float, 4> b = {n.box[0], n.box[1], n.box[2], n.box[3]};
    if (!pending) return b;
    const float mx = static_cast<float>(pending->dx - n.dx), my = static_cast<float>(pending->dy - n.dy);
    const float k = pending->percent > 0 && n.percent > 0
                        ? static_cast<float>(pending->percent) / static_cast<float>(n.percent)
                        : 1.0f;
    const float right = b[2] + mx, top = b[1] + my;
    return {right - (b[2] - b[0]) * k, top, right, top + (b[3] - b[1]) * k};
}

// hfmodset: "HFMS", the version, 0, 0, 0, the zone, a CRC-32 of the 56 bytes before it
inline std::vector<uint8_t> snapshot_bytes(const uint8_t* zone) {
    std::vector<uint8_t> b(kSnapshotSize, 0);
    std::memcpy(b.data(), "HFMS", 4);
    b[4] = kFileVersion;
    std::memcpy(&b[8], zone, kZone);
    put32(&b[56], crc32(b.data(), 56));
    return b;
}
inline bool parse_snapshot(const uint8_t* b, size_t size, uint8_t* zone) {
    if (!b || size != static_cast<size_t>(kSnapshotSize) || std::memcmp(b, "HFMS", 4) != 0 || b[4] != kFileVersion ||
        b[5] || b[6] || b[7] || get32(&b[56]) != crc32(b, 56))
        return false;
    std::memcpy(zone, &b[8], kZone);
    return true;
}

// ---------------------------------------------------------------- what the page shows, and a save
using Values = std::vector<int>;  // by slot: the place shown (-1: no row there)
// Every row's value: the zone's choice (`zone` may be null: none), else the default; over it the requests the zone has
// not seen
inline Values shown(const Rows& r, const uint8_t* zone, const Requests& q) {
    Values v(kSlots, -1);
    if (!r.ok) return v;
    const int mark = zone_mark(r, zone);
    for (int s = 0; s < kSlots; s++) {
        const Item* it = r.by_slot[s];
        if (!it) continue;
        const int kept = zone_place(r, *it, zone);
        v[s] = kept >= 0 ? kept : it->def;
        const int asked = q.code[s] - 1;
        if (q.serial && asked >= 0 && asked < static_cast<int>(it->values.size()) && asked_since(q.at[s], mark, q.serial))
            v[s] = asked;
    }
    return v;
}
inline Values defaults(const Rows& r) {
    Values v(kSlots, -1);
    if (!r.ok) return v;
    for (int s = 0; s < kSlots; s++)
        if (r.by_slot[s]) v[s] = r.by_slot[s]->def;
    return v;
}
// A save: every row whose value went from `before` to another in `after` is asked again at the next serial; false when
// nothing changed (the requests stay as they are)
inline bool ask(const Rows& r, Requests& q, const Values& before, const Values& after) {
    if (!r.ok || before.size() != static_cast<size_t>(kSlots) || after.size() != static_cast<size_t>(kSlots)) return false;
    bool any = false;
    const int serial = next_serial(q.serial);
    for (int s = 0; s < kSlots; s++) {
        const Item* it = r.by_slot[s];
        if (!it || after[s] == before[s] || after[s] < 0 || after[s] >= static_cast<int>(it->values.size())) continue;
        q.code[s] = static_cast<uint8_t>(after[s] + 1), q.at[s] = static_cast<uint8_t>(serial);
        any = true;
    }
    if (any) q.serial = serial, q.signature = r.signature;
    return any;
}

// Whether a row shows with the app's switches: each it needs is on (`on` answers by key)
template <typename On>
inline bool shows(const std::vector<std::string>& needs, On on) {
    for (const std::string& n : needs)
        if (!on(n)) return false;
    return true;
}

// The place option `id` has in the game for the character of `zone`: its choice, else its row's default (a zone that is
// not the mod's: the default); the first value, the game's own, while a switch its row needs is off (`on` answers by key);
// -1 when the rows have no such option
template <typename On>
inline int acting_place(const Rows& r, const std::string& id, const uint8_t* zone, On on) {
    for (const Item* item : r.by_slot) {
        if (!item || item->id != id || item->slot >= kOptions) continue;
        if (!shows(item->needs, on)) return 0;
        const int p = zone_place(r, *item, zone);
        return p >= 0 ? p : item->def;
    }
    return -1;
}

// The place wheel field `id` (e.g. "enabled") has in the game for the character of `zone`: its choice, else its row's
// default (a zone that is not the mod's: the default); 0 (off / first value) while a switch the wheel needs is off
// (`on` answers by key); -1 when the rows have no such wheel field
template <typename On>
inline int wheel_place(const Rows& r, const std::string& id, const uint8_t* zone, On on) {
    for (int s = kOptions; s < kSlots; s++) {
        const Item* item = r.by_slot[s];
        if (!item || item->id != id) continue;
        if (!shows(item->needs, on)) return 0;
        const int p = zone_place(r, *item, zone);
        return p >= 0 ? p : item->def;
    }
    return -1;
}

template <typename On>
inline int wheel_enabled(const Rows& rows, const uint8_t* zone, bool available, On on) {
    if (!available) return 0;
    // A partial description is unknown (-1), just like absent rows. Keep L usable.
    return wheel_place(rows, "enabled", zone, on);
}

// ---------------------------------------------------------------- the files
inline bool read_bytes(const std::string& path, std::vector<uint8_t>* out, size_t most) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out->clear();
    uint8_t buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
        out->insert(out->end(), buf, buf + n);
        if (out->size() > most) break;
    }
    std::fclose(f);
    return out->size() <= most;
}
// Written whole or not at all: a temporary file, synced, renamed over the old one
inline bool write_bytes(const std::string& path, const std::vector<uint8_t>& data) {
    const std::string temp = path + ".tmp";
    std::FILE* f = std::fopen(temp.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size() && std::fflush(f) == 0;
#ifdef _WIN32
    ok = ok && _commit(_fileno(f)) == 0;
#else
    ok = ok && fsync(fileno(f)) == 0;
#endif
    ok = (std::fclose(f) == 0) && ok;
#ifdef _WIN32
    if (ok) std::remove(path.c_str());
#endif
    if (ok) ok = std::rename(temp.c_str(), path.c_str()) == 0;
    if (!ok) std::remove(temp.c_str());
    return ok;
}
inline Rows read_rows(const std::string& path) {
    std::vector<uint8_t> b;
    if (!read_bytes(path, &b, kRowsMax)) {
        Rows none;
        none.error = "no rows file";
        return none;
    }
    return parse_rows(std::string(b.begin(), b.end()));
}

// Where the files are: the launcher's mod folder (its rows file) and the save folder (it holds sdmc/), set by
// android_main.cpp; empty: none (no section)
struct Paths {
    std::string mod_dir, save_root;
};
inline Paths& paths() {
    static Paths p;
    return p;
}
inline const char* const kExtdataIds[] = {"00001263", "00001261"};  // the American game's, the European game's
// The extdata's user/ folders of the save folder that are there (the game made them)
inline std::vector<std::string> user_dirs(const std::string& save_root) {
    std::vector<std::string> out;
    if (save_root.empty()) return out;
    const std::string zeros = "00000000000000000000000000000000";
    for (const char* id : kExtdataIds) {
        const std::string dir = save_root + "/sdmc/Nintendo 3DS/" + zeros + "/" + zeros + "/extdata/00000000/" + id + "/user";
        struct stat st {};
        if (stat(dir.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) out.push_back(dir);
    }
    return out;
}
inline std::string rows_path() { return paths().mod_dir.empty() ? std::string() : paths().mod_dir + "/" + kRowsFile; }
// The requests of the first good file of the save's folders (none: no file, or one made for other rows)
inline Requests read_requests(uint32_t signature) {
    Requests q;
    q.signature = signature;
    for (const std::string& dir : user_dirs(paths().save_root)) {
        std::vector<uint8_t> b;
        Requests found;
        if (read_bytes(dir + "/" + kRequestFile, &b, kRequestSize) && parse_requests(b.data(), b.size(), signature, &found))
            return found;
    }
    return q;
}
// Written in every folder; how many took it
inline int write_requests(const Requests& q) {
    int n = 0;
    const std::vector<uint8_t> b = request_bytes(q);
    for (const std::string& dir : user_dirs(paths().save_root)) n += write_bytes(dir + "/" + kRequestFile, b) ? 1 : 0;
    return n;
}
inline bool read_snapshot(uint8_t* zone) {
    for (const std::string& dir : user_dirs(paths().save_root)) {
        std::vector<uint8_t> b;
        if (read_bytes(dir + "/" + kSnapshotFile, &b, kSnapshotSize) && parse_snapshot(b.data(), b.size(), zone)) return true;
    }
    return false;
}
inline int write_snapshot(const uint8_t* zone) {
    int n = 0;
    const std::vector<uint8_t> b = snapshot_bytes(zone);
    for (const std::string& dir : user_dirs(paths().save_root)) n += write_bytes(dir + "/" + kSnapshotFile, b) ? 1 : 0;
    return n;
}

// ---------------------------------------------------------------- the game's side (heavenfall_modset_live.cpp)
// What the mailbox held at the last two frames that agreed: `running` once the game's frames fill it (the mod's code
// runs), `character` while a character is loaded (`zone` is theirs, after the requests it has had)
struct Live {
    bool running = false, character = false;
    std::array<uint8_t, kZone> zone{};
};
Live live_snapshot();
// The requests the mailbox holds from now on (a save of the page, written in hfmodreq too)
void live_set(const Requests& q);
// The place option `id` has in the game for the character in play (acting_place, with the app's switches as the game
// read them at its start); -1 with no character, no mailbox or no such option
int live_acting_place(const std::string& id);
// Whether Heavenfall's Radial Menu is on for the character in play (1 on, 0 off, -1 not read yet / no rows file)
int live_wheel_enabled();
// B235: Heavenfall's Hunters for Hire menu runs (the mailbox's `screens` byte, a version 2 set's; false without one)
bool live_hire_menu();
// heavenfall: the HUD editor's map piece. HUD Layout's minimap as the game said it is at its last frame (`on`: a set with
// hud_request whose game has written it), and the request it has not applied yet (`pending`, `want`)
struct HudLayout {
    bool on = false;
    HudNow now;
    bool pending = false;
    HudAsk want;
};
HudLayout live_hud_layout();
// A request for the minimap, written at the game's next frame (a newer one before it replaces it); false without a set
// that takes them
bool live_hud_ask(const HudAsk& want);

}  // namespace hfms
