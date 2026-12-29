// Host tests of heavenfall_modset.h (the settings panel's Mods & Cheats > Heavenfall > Mod Settings: the rows file, the
// zone's values, the requests and their files): plain C++17, no framework. Build and run: app_native/tests/run_tests.sh
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#include "../heavenfall_modset.h"

static int failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

// A rows file as Heavenfall's app_rows.py writes it: a group with an option of 3 values (option 4, the low half of byte
// 12), a Cheats row (option 51, the high half of byte 35) and the wheel with its on / off field (byte 7, codes 2 and 1)
static std::string rows_text(const std::string& mailbox_version = "1", const std::string& extra_row = "") {
    return std::string("{\"format\": \"heavenfall.mod_settings_rows\", \"version\": 1, \"signature\": 3735928559,"
                       " \"title\": {\"en\": \"Mod Settings\", \"es\": \"Ajustes del mod\"},"
                       " \"help\": {\"en\": \"h\", \"es\": \"h\"}, \"shown_from\": {\"en\": \"f\", \"es\": \"f\"},"
                       " \"shown_none\": {\"en\": \"n\", \"es\": \"n\"},"
                       " \"zone\": {\"size\": 48, \"magic\": \"RADL\", \"version\": 3, \"mark\": 36},"
                       " \"mailbox\": {\"address\": 18554636, \"size\": 176, \"magic\": 1112360520, \"version\": ") +
           mailbox_version +
           ", \"zone_at\": 8, \"asked_at\": 56, \"options\": 52, \"wheel\": 6}, \"rows\": [\n"
           "  {\"kind\": \"list\", \"name\": {\"en\": \"Camera\", \"es\": \"C\\u00e1mara\"}, \"help\": {\"en\": \"x\", \"es\": \"y\"},"
           " \"rows\": [{\"kind\": \"option\", \"id\": \"camera_speed\", \"option\": 4, \"name\": {\"en\": \"Speed\", \"es\": \"Velocidad\"},"
           " \"help\": {\"en\": \"a\", \"es\": \"b\"}, \"values\": [{\"en\": \"1x\", \"es\": \"1x\"}, {\"en\": \"2x\", \"es\": \"2x\"},"
           " {\"en\": \"3x\", \"es\": \"3x\"}], \"default\": 1, \"zone\": {\"byte\": 12, \"shift\": 0, \"mask\": 15, \"codes\": [1, 2, 3]},"
           " \"needs\": []}" + extra_row + "]},\n"
           "  {\"kind\": \"list\", \"name\": {\"en\": \"Cheats\", \"es\": \"Trucos\"}, \"help\": {\"en\": \"c\", \"es\": \"c\"}, \"rows\": ["
           "{\"kind\": \"option\", \"id\": \"cheat_autotracker\", \"option\": 51, \"name\": {\"en\": \"Autotracker\", \"es\": \"Rastreo\"},"
           " \"help\": {\"en\": \"a\", \"es\": \"b\"}, \"values\": [{\"en\": \"No\", \"es\": \"No\"}, {\"en\": \"Yes\", \"es\": \"S\\u00ed\"}],"
           " \"default\": 0, \"zone\": {\"byte\": 35, \"shift\": 4, \"mask\": 15, \"codes\": [1, 2]}, \"needs\": [\"cheats\"]}]},\n"
           "  {\"kind\": \"wheel\", \"id\": \"radial_menu\", \"name\": {\"en\": \"Radial Menu\", \"es\": \"Men\\u00fa radial\"},"
           " \"help\": {\"en\": \"w\", \"es\": \"w\"}, \"note\": {\"en\": \"Edit Slots\", \"es\": \"Editar\"}, \"needs\": [\"quality_of_life\"],"
           " \"fields\": [{\"field\": 1, \"id\": \"enabled\", \"name\": {\"en\": \"Item wheel\", \"es\": \"Rueda\"},"
           " \"values\": [{\"en\": \"Disabled\", \"es\": \"Desactivado\"}, {\"en\": \"Enabled\", \"es\": \"Activado\"}], \"default\": 0,"
           " \"zone\": {\"byte\": 7, \"shift\": 0, \"mask\": 3, \"codes\": [2, 1]}}]}\n"
           "]}\n";
}

// The same file in version 2 (Heavenfall's app_rows.py since the wide options and B235): the zone's mark in byte 9, the
// mailbox of 180 bytes with its `screens` byte at 176, and option 30 a wide option of 23 values (Damage Dealt): its low
// half in byte 25, its high four bits in byte 36's low half
static std::string wide_row(const std::string& high) {
    std::string values, codes;
    for (int v = 0; v < 23; v++) {
        values += std::string(v ? ", " : "") + "{\"en\": \"v" + std::to_string(v) + "\", \"es\": \"v\"}";
        codes += std::string(v ? ", " : "") + std::to_string(v + 1);
    }
    return ",\n{\"kind\": \"option\", \"id\": \"cheat_damage_dealt\", \"option\": 30, \"name\": {\"en\": \"Damage\", \"es\": \"Da\\u00f1o\"},"
           " \"values\": [" + values + "], \"default\": 19, \"zone\": {\"byte\": 25, \"shift\": 0, \"mask\": 15, \"codes\": [" + codes +
           "]" + high + "}, \"needs\": [\"cheats\"]}";
}
static std::string rows_v2_text(const std::string& high = ", \"high\": {\"byte\": 36, \"shift\": 0}", const char* size = "180",
                                const char* version = "2") {
    std::string t = rows_text("1", wide_row(high));
    t.replace(t.find("\"version\": 1,"), 13, std::string("\"version\": ") + version + ",");
    t.replace(t.find("\"mark\": 36"), 10, "\"mark\": 9");
    t.replace(t.find("\"size\": 176"), 11, std::string("\"size\": ") + size);
    t.replace(t.find("\"wheel\": 6}"), 11, "\"wheel\": 6, \"screens_at\": 176, \"screens\": {\"hire_menu\": 1}}");
    return t;
}

static void zone_of(uint8_t* zone, int option4_code, int mark) {
    std::memset(zone, 0, hfms::kZone);
    std::memcpy(zone, "RADL", 4);
    zone[4] = 3;
    zone[12] = static_cast<uint8_t>(0xF0 | option4_code);
    zone[36] = static_cast<uint8_t>(mark);
}

int main() {
    using namespace hfms;
    // the file as app_rows.py writes it reads whole: texts (with \u escapes as UTF-8), slots, defaults, the mailbox
    const Rows r = parse_rows(rows_text());
    CHECK(r.ok);
    CHECK(r.signature == 3735928559u && r.mailbox == 18554636u && r.zone_magic == "RADL" && r.zone_version == 3 && r.mark == 36);
    CHECK(r.rows.size() == 3 && r.rows[0].name.es == "C\xC3\xA1mara" && r.rows[2].kind == Node::Wheel);
    CHECK(r.by_slot[4] && r.by_slot[4]->def == 1 && r.by_slot[4]->values.size() == 3);
    CHECK(r.by_slot[51] && r.by_slot[51]->needs.size() == 1 && r.by_slot[51]->needs[0] == "cheats");
    CHECK(r.by_slot[kOptions + 1] && r.by_slot[kOptions + 1]->needs[0] == "quality_of_life");
    CHECK(!r.by_slot[0] && !r.by_slot[kOptions]);
    CHECK(r.title.in(true) == "Ajustes del mod" && r.title.in(false) == "Mod Settings");

    // a damaged or foreign file is no rows file: no section, never a wrong value
    CHECK(!parse_rows(rows_text("2")).ok);                                   // another mailbox version
    CHECK(!parse_rows(rows_text().substr(0, 200)).ok);                       // cut short
    CHECK(!parse_rows("").ok && !parse_rows("[]").ok);
    {
        std::string past = rows_text();  // a code past its mask: a value the zone cannot hold
        past.replace(past.find("\"codes\": [1, 2, 3]"), 18, "\"codes\": [1, 2, 99]");
        CHECK(!parse_rows(past).ok);
        std::string twice = rows_text(",\n{\"kind\": \"option\", \"id\": \"x\", \"option\": 4, \"name\": {\"en\": \"X\", \"es\": \"X\"},"
                                      " \"values\": [{\"en\": \"a\", \"es\": \"a\"}], \"default\": 0,"
                                      " \"zone\": {\"byte\": 12, \"shift\": 0, \"mask\": 15, \"codes\": [1]}}");
        CHECK(!parse_rows(twice).ok);                                        // the same option twice
        std::string byte = rows_text();
        byte.replace(byte.find("\"byte\": 12"), 10, "\"byte\": 48");
        CHECK(!parse_rows(byte).ok);                                         // past the zone
        std::string def = rows_text();
        def.replace(def.find("\"default\": 1"), 12, "\"default\": 3");
        CHECK(!parse_rows(def).ok);                                          // a default the row has not
    }

    // the zone's values: the choice kept, else the default; a zone that is not the mod's holds none
    uint8_t zone[kZone];
    zone_of(zone, 3, 0);
    Requests none;
    Values v = shown(r, zone, none);
    CHECK(v[4] == 2 && v[51] == 0 && v[kOptions + 1] == 0 && v[0] == -1);
    zone[7] = 1;  // the wheel on (code 1: place 1)
    CHECK(shown(r, zone, none)[kOptions + 1] == 1);
    zone[0] = 'X';
    CHECK(shown(r, zone, none)[4] == 1);
    CHECK(shown(r, nullptr, none)[4] == 1);

    // what the game acts on for a character (the touch controls ask it: Hide Item Bar (L) takes the item bar's touch zone
    // away): the choice, else the default; the first value while a switch the row needs is off; -1 without the row
    {
        auto all_on = [](const std::string&) { return true; };
        auto none_on = [](const std::string&) { return false; };
        zone_of(zone, 3, 0);
        CHECK(acting_place(r, "camera_speed", zone, all_on) == 2);
        zone[35] = 0x20;  // the Autotracker's choice: Yes (code 2, the high half)
        CHECK(acting_place(r, "cheat_autotracker", zone, all_on) == 1);
        CHECK(acting_place(r, "cheat_autotracker", zone, none_on) == 0);  // (the Cheats switch off: the game's own)
        zone[0] = 'X';                                                     // (a zone that is not the mod's: the default)
        CHECK(acting_place(r, "camera_speed", zone, all_on) == 1);
        CHECK(acting_place(r, "item_bar_hide", zone, all_on) == -1);
        CHECK(acting_place(r, "enabled", zone, all_on) == -1);             // (wheel fields stay apart from options)
    }

    // what the game acts on for the Radial Menu's fields (the pad asks "enabled" so holding L keeps the port's camera
    // when the wheel is off): the choice, else the default (0, Disabled); 0 while Quality of life is off; -1 without it
    {
        auto all_on = [](const std::string&) { return true; };
        auto qol_off = [](const std::string& key) { return key != "quality_of_life"; };
        zone_of(zone, 3, 0);
        CHECK(wheel_place(r, "enabled", zone, all_on) == 0);               // (unset: default 0, Disabled)
        zone[7] = 2 | (1 << 2) | (3 << 4);                                 // (Disabled with Auto-Combine and trigger set)
        CHECK(wheel_place(r, "enabled", zone, all_on) == 0);
        zone[7] = 1 | (2 << 2) | (4 << 4);                                 // (Enabled with Auto-Combine and ZR set)
        CHECK(wheel_enabled(r, zone, true, all_on) == 1);
        CHECK(wheel_enabled(r, zone, false, all_on) == 0);
        CHECK(wheel_enabled(r, zone, true, qol_off) == 0);
        std::string partial = rows_text();
        partial.replace(partial.find("enabled"), 7, "position");
        const auto missing = parse_rows(partial);
        CHECK(missing.ok && wheel_enabled(missing, zone, true, all_on) == -1);
        CHECK(wheel_place(r, "enabled", zone, qol_off) == 0);              // (Quality of life switch off: wheel off)
        zone[0] = 'X';                                                     // (not the mod's zone: default 0)
        CHECK(wheel_place(r, "enabled", zone, all_on) == 0);
        CHECK(wheel_place(r, "enabled", nullptr, all_on) == 0);
        CHECK(wheel_place(r, "position", zone, all_on) == -1);             // (missing field)
        CHECK(wheel_place(Rows(), "enabled", zone, all_on) == -1);         // (no wheel row)
    }

    // a request the zone has not seen shows over it; one it has (its mark) does not
    Requests q;
    q.serial = 5, q.code[4] = 1, q.at[4] = 5, q.signature = r.signature;
    zone_of(zone, 3, 4);
    CHECK(shown(r, zone, q)[4] == 0);
    zone_of(zone, 3, 5);
    CHECK(shown(r, zone, q)[4] == 2);
    zone_of(zone, 3, 0);
    zone[0] = 0;  // never chose anything: every request is its
    CHECK(shown(r, zone, q)[4] == 0);

    // the game's serials: on past 255; a zone marked 250 sees 251..3, not 250 or 4
    CHECK(asked_since(251, 250, 3) && asked_since(255, 250, 3) && asked_since(1, 250, 3) && asked_since(3, 250, 3));
    CHECK(!asked_since(250, 250, 3) && !asked_since(200, 250, 3) && !asked_since(4, 250, 3) && !asked_since(0, 0, 3));
    CHECK(asked_since(7, 0, 9) && next_serial(255) == 1 && next_serial(0) == 1 && next_serial(4) == 5);

    // a save asks only the rows changed, all at the next serial
    {
        Requests s;
        s.serial = 255;
        Values before = defaults(r), after = before;
        CHECK(!ask(r, s, before, after) && s.serial == 255);
        after[4] = 2, after[kOptions + 1] = 1;
        CHECK(ask(r, s, before, after));
        CHECK(s.serial == 1 && s.code[4] == 3 && s.at[4] == 1 && s.code[kOptions + 1] == 2 && s.at[kOptions + 1] == 1);
        CHECK(s.code[51] == 0 && s.at[51] == 0 && s.signature == r.signature);
        Values later = after;
        later[51] = 1;
        CHECK(ask(r, s, after, later) && s.serial == 2 && s.at[4] == 1 && s.at[51] == 2);
        Values bad = later;
        bad[4] = 7;  // a place the row has not: never asked
        Requests t = s;
        CHECK(!ask(r, t, later, bad) && t == s);
    }

    // hfmodreq: written and read back; a damaged one, one of another size or made for other rows is none
    {
        Requests s;
        s.serial = 9, s.signature = r.signature, s.code[4] = 2, s.at[4] = 9, s.code[kOptions + 1] = 1, s.at[kOptions + 1] = 8;
        std::vector<uint8_t> b = request_bytes(s);
        CHECK(b.size() == static_cast<size_t>(kRequestSize) && std::memcmp(b.data(), "HFMR", 4) == 0 && b[4] == 1 && b[5] == 9);
        CHECK(b[12 + 4] == 2 && b[64 + 4] == 9 && b[116 + 1] == 1 && b[122 + 1] == 8);
        Requests back;
        CHECK(parse_requests(b.data(), b.size(), r.signature, &back) && back == s);
        CHECK(!parse_requests(b.data(), b.size(), r.signature + 1, &back) && back.serial == 0);
        std::vector<uint8_t> flipped = b;
        flipped[20] ^= 1;
        CHECK(!parse_requests(flipped.data(), flipped.size(), r.signature, &back));
        CHECK(!parse_requests(b.data(), b.size() - 1, r.signature, &back));
        std::vector<uint8_t> unasked = b;  // a place without its serial
        unasked[64 + 4] = 0;
        put32(&unasked[128], crc32(unasked.data(), 128));
        CHECK(!parse_requests(unasked.data(), unasked.size(), r.signature, &back));
        // the mailbox's table: the app's mark, the serial, the version, then the codes and serials where the game reads them
        const auto t = mailbox_table(s);
        CHECK(t.size() == 120u && t[0] == 1 && t[1] == 9 && t[2] == 1 && t[3] == 0);
        CHECK(t[4 + 4] == 2 && t[4 + 52 + 4] == 9 && t[4 + 104 + 1] == 1 && t[4 + 110 + 1] == 8);
        CHECK(mailbox_table(Requests())[0] == 0);
    }

    // hfmodset: written and read back; a damaged one is none
    {
        zone_of(zone, 2, 7);
        std::vector<uint8_t> b = snapshot_bytes(zone);
        uint8_t back[kZone];
        CHECK(b.size() == static_cast<size_t>(kSnapshotSize) && parse_snapshot(b.data(), b.size(), back) && std::memcmp(back, zone, kZone) == 0);
        b[30] ^= 4;
        CHECK(!parse_snapshot(b.data(), b.size(), back));
    }

    // CRC-32 as zlib's
    CHECK(crc32(reinterpret_cast<const uint8_t*>("123456789"), 9) == 0xCBF43926u);

    // a row shows only with every switch it needs on
    auto cheats_off = [](const std::string& key) { return key != "cheats"; };
    CHECK(!shows(r.by_slot[51]->needs, cheats_off) && shows(r.by_slot[4]->needs, cheats_off));

    // the files in the save folder: written in each extdata user/ folder the game made there, read back; none without one
    {
        namespace fs = std::filesystem;
        const fs::path root = fs::temp_directory_path() / "hfms_test";
        fs::remove_all(root);
        paths().save_root = root.generic_string();
        Requests s;
        s.serial = 3, s.signature = r.signature, s.code[4] = 1, s.at[4] = 3;
        CHECK(user_dirs(paths().save_root).empty() && write_requests(s) == 0 && read_requests(r.signature).serial == 0);
        const std::string zeros = "00000000000000000000000000000000";
        fs::create_directories(root / "sdmc" / "Nintendo 3DS" / zeros / zeros / "extdata" / "00000000" / "00001261" / "user");
        CHECK(user_dirs(paths().save_root).size() == 1u && write_requests(s) == 1 && read_requests(r.signature) == s);
        CHECK(read_requests(r.signature + 1).serial == 0);  // made for other rows: none
        zone_of(zone, 1, 3);
        uint8_t back[kZone];
        CHECK(!read_snapshot(back) && write_snapshot(zone) == 1 && read_snapshot(back) && std::memcmp(back, zone, kZone) == 0);
        fs::remove_all(root);
    }

    // B366: where the app tells Heavenfall's HUD Layout editor what it shows of the top screen (the rows file's own key
    // `hud_view`, which an app of 1.1.1 or older never reads): read when it is there and right, else none, and the set's
    // Mod Settings still read whole either way
    {
        std::string with = rows_v2_text();
        const std::string rows_key = "\"rows\": [";
        with.insert(with.find(rows_key), "\"hud_view\": {\"address\": 18554892, \"size\": 16}, ");
        const Rows v = parse_rows(with);
        CHECK(v.ok && v.hud_view == 18554892u);
        CHECK(parse_rows(rows_v2_text()).ok && parse_rows(rows_v2_text()).hud_view == 0);       // an older set: none
        std::string odd = with;
        odd.replace(odd.find("\"size\": 16"), 10, "\"size\": 20");
        CHECK(parse_rows(odd).ok && parse_rows(odd).hud_view == 0);                             // another shape: none
        std::string unaligned = with;
        unaligned.replace(unaligned.find("18554892"), 8, "18554893");
        CHECK(parse_rows(unaligned).ok && parse_rows(unaligned).hud_view == 0);
    }
    // B366: what is written there. A 520-pixel picture (a 2772 x 1280 phone) shows the game's 400 in its middle: -60 to
    // 460; the map, drawn at 0.8 about its corner (400, 0) and moved 30 pixels left out of the touch controls' way, sees
    // that picture from -137.5 to 512.5 and 0 to 300 in its own pixels. Breaks if HUD Layout's editor stops the map short
    // of the corners the player sees (or lets it off them)
    {
        const std::array<uint8_t, kHudViewSize> v = hud_view(-60.0f, 460.0f, -30.0f, 0.0f, 0.8f, 400.0f, 0.0f);
        auto at = [&](int i) { return static_cast<int16_t>(v[2 * i] | v[2 * i + 1] << 8); };
        CHECK(at(0) == -60 && at(1) == 0 && at(2) == 460 && at(3) == 240);
        CHECK((at(4) == -137 || at(4) == -138) && at(5) == 0 && (at(6) == 512 || at(6) == 513) && at(7) == 300);
        const std::array<uint8_t, kHudViewSize> plain = hud_view(0.0f, 400.0f, 0.0f, 0.0f, 1.0f, 400.0f, 0.0f);
        auto p = [&](int i) { return static_cast<int16_t>(plain[2 * i] | plain[2 * i + 1] << 8); };
        CHECK(p(0) == 0 && p(2) == 400 && p(4) == 0 && p(6) == 400 && p(7) == 240);   // the console's 400: as installed
    }

    // The HUD editor's map piece is Heavenfall's HUD Layout minimap: where the app asks for it (the rows file's own key
    // `hud_request`, with the minimap's number and the exact bit) read when it is there and right, else none (an older
    // set: the editor offers no map piece), and the set's Mod Settings still read whole either way
    {
        std::string with = rows_v2_text();
        const std::string rows_key = "\"rows\": [";
        with.insert(with.find(rows_key),
                    "\"hud_request\": {\"address\": 18554904, \"size\": 24, \"minimap\": 0, \"exact\": 128}, ");
        const Rows v = parse_rows(with);
        CHECK(v.ok && v.hud_request == 18554904u && v.hud_minimap == 0 && v.hud_exact == 128);
        CHECK(parse_rows(rows_v2_text()).ok && parse_rows(rows_v2_text()).hud_request == 0);    // an older set: none
        auto broken = [&](const char* from, const char* to) {
            std::string odd = with;
            odd.replace(odd.find(from), std::strlen(from), to);
            const Rows o = parse_rows(odd);
            return o.ok && o.hud_request == 0;
        };
        CHECK(broken("\"size\": 24", "\"size\": 16"));             // another shape
        CHECK(broken("18554904", "18554906"));                     // unaligned
        CHECK(broken("\"minimap\": 0", "\"minimap\": 8"));         // past HUD Layout's 8 elements
        CHECK(broken("\"exact\": 128", "\"exact\": 3"));           // not one bit past the element's number
    }
    // What the app writes and reads there. Breaks if the game reads another size, move or element than the editor
    // shows, a new request carries the serial the game saw last (it would never be applied), or the piece is drawn
    // elsewhere than the game draws the map
    {
        HudAsk a;
        a.percent = 80, a.dx = -50, a.dy = 300;
        std::array<uint8_t, kHudAskSize> b = hud_ask_bytes(7, 0, 128, a);
        CHECK(b[0] == 7 && b[1] == 0 && b[2] == 80 && b[kHudWideAt] == 1);  // (3: B900's, in every request)
        CHECK(static_cast<int16_t>(b[4] | b[5] << 8) == -50 && static_cast<int16_t>(b[6] | b[7] << 8) == 300);
        a.exact = true, a.percent = 999, a.dx = -40000;
        b = hud_ask_bytes(8, 0, 128, a);
        CHECK(b[1] == 128 && b[2] == 255 && static_cast<int16_t>(b[4] | b[5] << 8) == -32768);
        CHECK(hud_next_serial(0, 0) == 1 && hud_next_serial(3, 3) == 4 && hud_next_serial(255, 9) == 1);
        CHECK(hud_next_serial(0, 1) == 2 && hud_next_serial(255, 1) == 2);   // never the serial the game saw last

        // the game's part: applied 7, shown, 80 %, a choice, its move (-50, 30), drawn at 248, 46 - 350, 164
        const uint8_t game[16] = {7, 1, 80, 0, 0xCE, 0xFF, 30, 0, 248, 0, 46, 0, 0x5E, 0x01, 164, 0};
        const HudNow now = hud_now(game);
        CHECK(now.applied == 7 && now.shown && now.percent == 80 && !now.installed && now.dx == -50 && now.dy == 30);
        CHECK(now.box[0] == 248 && now.box[1] == 46 && now.box[2] == 350 && now.box[3] == 164);
        const HudAsk same = hud_ask_of(now);
        CHECK(same.percent == 80 && same.dx == -50 && same.dy == 30 && !same.exact);
        std::array<float, 4> box = hud_box(now, nullptr);
        CHECK(box[0] == 248 && box[1] == 46 && box[2] == 350 && box[3] == 164);
        HudAsk moved = same;                                        // dragged 10 right and 5 up, then 100 %
        moved.dx += 10, moved.dy -= 5, moved.percent = 100;
        box = hud_box(now, &moved);
        CHECK(box[2] == 360 && box[1] == 41);                       // the corner moved
        CHECK(box[2] - box[0] > 127.0f && box[2] - box[0] < 128.0f && box[3] - box[1] > 147.0f && box[3] - box[1] < 148.0f);
        HudAsk installed;                                           // Reset: the installed size, which the app does not know
        box = hud_box(now, &installed);
        CHECK(box[2] == 400 && box[1] == 16 && box[2] - box[0] == 102);   // moved back, its size kept until the game says
        uint8_t at_installed[16] = {7, 1, 70, 1};
        CHECK(hud_now(at_installed).installed && hud_ask_of(hud_now(at_installed)).percent == 0);
    }

    // version 2: a set made after the wide options and B235 reads whole, and a version 1 set still does (above).
    // Heavenfall's damage multipliers (23 values) broke the whole page before: their codes past 15 were refused
    {
        const Rows w = parse_rows(rows_v2_text());
        CHECK(w.ok && w.mark == 9 && w.screens_at == 176 && w.hire_menu_bit == 1);
        CHECK(r.screens_at == -1 && r.hire_menu_bit == 0);                          // version 1: no screens byte
        const Item* dmg = w.by_slot[30];
        CHECK(dmg && dmg->values.size() == 23u && dmg->zone.high_byte == 36 && dmg->zone.high_shift == 0);
        uint8_t z[kZone];
        zone_of(z, 1, 0);
        z[9] = 5;                                                                   // the mark, now in byte 9
        z[25] = 0xF0 | (23 & 0xF), z[36] = 0xF0 | (23 >> 4);                        // place 22: code 23 split in two halves
        CHECK(zone_place(w, *dmg, z) == 22 && zone_mark(w, z) == 5);
        z[25] = 0xF0 | 7, z[36] = 0xF0;                                             // code 7: place 6, high half 0
        CHECK(zone_place(w, *dmg, z) == 6);
        CHECK(!parse_rows(rows_v2_text("")).ok);                                    // 23 values with no high half
        CHECK(!parse_rows(rows_v2_text(", \"high\": {\"byte\": 36, \"shift\": 3}")).ok);  // a half is 0 or 4
        CHECK(!parse_rows(rows_v2_text(", \"high\": {\"byte\": 48, \"shift\": 0}")).ok);  // past the zone
        CHECK(!parse_rows(rows_v2_text(", \"high\": {\"byte\": 36, \"shift\": 0}", "176")).ok);  // v2's mailbox is 180
        CHECK(!parse_rows(rows_v2_text(", \"high\": {\"byte\": 36, \"shift\": 0}", "180", "3")).ok);  // a later version
        Requests q;
        q.serial = 1, q.signature = w.signature, q.code[30] = 23, q.at[30] = 1;
        Requests back;
        CHECK(parse_requests(request_bytes(q).data(), kRequestSize, w.signature, &back) && back == q);
        CHECK(mailbox_table(q)[4 + 30] == 23);
    }

    // B235: a town with Heavenfall's Hunters for Hire menu up is a menu for the app (faded buttons, the menu pad); a
    // quest, or the menu down, keeps the game's own answer
    CHECK(menu_with_screens(0, true, true) == 1 && menu_with_screens(0, true, false) == 0);
    CHECK(menu_with_screens(0, false, true) == 0 && menu_with_screens(1, true, false) == 1);
    CHECK(menu_with_screens(-1, false, false) == -1);

    // B906: two reads agree though the game counted a frame between them; the character, the wheel, a choice do not
    {
        uint8_t first[kMailboxSize] = {}, next[kMailboxSize] = {};
        CHECK(same_game_part(first, next));
        next[kMailboxFrameAt] = 1, next[kMailboxAskedAt] = 1;
        CHECK(same_game_part(first, next));
        for (int at : {0, 4, 5, 7, kMailboxZoneAt, kMailboxAskedAt - 1}) {
            next[at] = 1;
            CHECK(!same_game_part(first, next));
            next[at] = 0;
        }
    }

    std::printf("%s: %d failed\n", __FILE__, failures);
    return failures;
}
