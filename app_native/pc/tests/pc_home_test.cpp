// Host tests of pc_home.cpp (Heavenfall's mod on the PC): installed.json (InstalledTest.java's cases and its exact text),
// the bundled editions table and the variants, the update's plan (UpdatePlan's decisions), the mod's code digest
// (ModCode's lines), the swap and its recovery, the save's copy before an update, the flag files, load_order.txt, the
// --mount arguments, and the update itself over the applier's synthetic fixtures (heavenfall/jni/test/fixtures) served
// by a local test release: a first mount, a variant, MH XX, up to date, a newer release, offline, a mod changed by hand,
// a game the set was not made for, a swap cut short, and the code library's record. Plain C++20, no framework; Windows
// only. Build and run: app_native/pc/tests/run_tests.sh (`pc_home_test <work folder> <fixtures>`).
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <io.h>

#include "test_server.h"
#include "../pc_home.h"
#include "../../auto_save.h"
#include "../../../mh4n/native/src/services/fs/extdata_seed.h"  // heavenfall: the extdata service's seed (P8)

namespace fs = std::filesystem;
using namespace hfhome;

static int failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

static std::string sha(char c) { return std::string(64, c); }
static void Spit(const fs::path& p, const std::string& s) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << s;
}
static std::string Slurp(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}
static std::string Sha(const fs::path& p) {
    std::string h;
    return pcrel::sha256_file(p.string(), &h) ? h : "";
}
static std::string ShaOf(const std::string& data, const fs::path& scratch) {
    Spit(scratch, data);
    return Sha(scratch);
}
static std::string Replace(std::string s, const std::string& from, const std::string& to) {
    const size_t at = s.find(from);
    if (at != std::string::npos) s.replace(at, from.size(), to);
    return s;
}

// ---- installed.json (InstalledTest.java)
static const LibraryFile FILE_7{sha('f'), 120, 7};
static Installed Built() {
    Installed i = Installed::fresh("beta", "0.2.3", "HeavenfallBeta-android-USA.hfpatch", sha('a'), false, sha('b'), sha('c'), "");
    return i.with_library("tools-7", sha('c'), FILE_7);
}
static void installed_json() {
    {  // the record written is the record read, and its text is the Java side's, byte for byte
        const Installed i = Built();
        const std::string json = i.to_json();
        CHECK(json == "{\"format\":2,\"edition\":\"beta\",\"mod_version\":\"0.2.3\",\"set_name\":\"HeavenfallBeta-android-USA.hfpatch\","
                      "\"set_sha256\":\"" + sha('a') + "\",\"xx\":false,\"code_sha256\":\"" + sha('b') +
                      "\",\"mod_code_sha256\":\"" + sha('c') + "\",\"library_id\":\"tools-7\",\"library_code_sha256\":\"" + sha('c') +
                      "\",\"library_sha256\":\"" + sha('f') + "\",\"library_size\":120,\"library_modified_ms\":7,\"region\":\"usa\"}");
        Installed back;
        CHECK(installed_parse(json, &back));
        CHECK(back.edition == "beta" && back.mod_version == "0.2.3" && back.set_name == "HeavenfallBeta-android-USA.hfpatch");
        CHECK(back.set_sha256 == sha('a') && !back.xx && back.code_sha256 == sha('b') && back.mod_code_sha256 == sha('c'));
        CHECK(back.library_id == "tools-7" && back.library_code_sha256 == sha('c') && back.has_library);
        CHECK(back.library_file.sha256 == sha('f') && back.library_file.size == 120 && back.library_file.modified_ms == 7);
        CHECK(back.to_json() == json);
    }
    {  // (A16) the variant is kept, a record from before has none, the library's record stays
        const Installed i = Built().applied("0.2.3", "s.hfpatch", sha('a'), false, sha('b'), sha('c'), "HUD80");
        Installed back;
        CHECK(installed_parse(i.to_json(), &back) && back.variant == "HUD80" && back.library_id == "tools-7");
        CHECK(installed_parse(Built().to_json(), &back) && back.variant.empty());
        CHECK(Built().to_json().find("variant") == std::string::npos);
        CHECK(installed_parse(Replace(i.to_json(), "HUD80", "..\\/x"), &back) && back.variant.empty());
        CHECK(i.applied("0.2.3", "s.hfpatch", sha('a'), false, sha('b'), sha('c'), "").variant.empty());
    }
    {  // no library yet: empty library fields, no library keys
        const Installed i = Installed::fresh("beta", "0.2.3", "s.hfpatch", sha('a'), true, sha('b'), sha('c'), "");
        Installed back;
        CHECK(installed_parse(i.to_json(), &back) && back.library_id.empty() && back.library_code_sha256.empty() && !back.has_library && back.xx);
        CHECK(library_state(&back, false, "", "tools-7", false) == Library::none);
        CHECK(library_state(&back, true, "tools-7", "tools-7", false) == Library::unknown);
    }
    {  // damaged, edited and older records are refused (nothing installed)
        const std::string good = Built().to_json();
        const std::vector<std::string> bad = {
            "", "{", "[]", Replace(good, "\"format\":2", "\"format\":1"), Replace(good, sha('a'), "xyz"),
            Replace(good, "\"xx\":false", "\"xx\":\"no\""), Replace(good, "\"edition\":\"beta\"", "\"edition\":\"\""),
            Replace(good, "\"library_id\":\"tools-7\"", "\"library_id\":\"\""),
            Replace(good, "\"library_sha256\":\"" + sha('f') + "\"", "\"library_sha256\":\"\""),
            Replace(good, "\"mod_code_sha256\":\"" + sha('c') + "\"", "\"mod_code_sha256\":\"\"")};
        for (const std::string& text : bad) {
            Installed back;
            std::string why;
            const bool read = installed_parse(text, &back, &why);
            if (read) std::printf("  (must be refused: %s)\n", text.c_str());
            CHECK(!read && !why.empty());
        }
    }
    {  // the library is good only when it is the recorded file, built by these tools from the installed mod's code
        const Installed i = Built();
        CHECK(library_state(&i, false, "", "tools-7", false) == Library::none);
        CHECK(library_state(&i, true, "tools-7", "tools-7", false) == Library::unknown);
        CHECK(library_state(&i, true, "tools-6", "tools-7", true) == Library::other_tools);
        CHECK(library_state(&i, true, "", "tools-7", true) == Library::other_tools);
        CHECK(library_state(&i, true, "tools-7", "tools-7", true) == Library::good);
        const Installed new_code = i.applied("0.2.4", "s.hfpatch", sha('c'), false, sha('d'), sha('e'), "");
        CHECK(library_state(&new_code, true, "tools-7", "tools-7", true) == Library::other_mod);
        const Installed same_code = i.applied("0.2.4", "s.hfpatch", sha('c'), false, sha('b'), sha('c'), "");
        CHECK(library_state(&same_code, true, "tools-7", "tools-7", true) == Library::good);
        CHECK(library_state(&i, true, "tools-7", "tools-8", true) == Library::other_tools);
        const Installed rebuilt = new_code.with_library("tools-7", sha('e'), FILE_7);
        CHECK(library_state(&rebuilt, true, "tools-7", "tools-7", true) == Library::good);
        CHECK(library_state(nullptr, true, "tools-7", "tools-7", true) == Library::unknown);
        CHECK(library_state(nullptr, false, "", "tools-7", false) == Library::none);
    }
    {  // the library's id, its code's digest and its file go together
        Installed a = Installed::fresh("beta", "1", "s", sha('a'), false, sha('b'), sha('c'), "");
        a.library_id = "tools-7", a.library_code_sha256 = sha('c');
        CHECK(!installed_check(&a).empty());
        Installed b = Installed::fresh("beta", "1", "s", sha('a'), false, sha('b'), sha('c'), "");
        b.has_library = true, b.library_file = FILE_7;
        CHECK(!installed_check(&b).empty());
    }
    {  // hashes in capitals are the same hashes
        Installed i = Installed::fresh("beta", "1", "s", sha('A'), false, sha('B'), sha('C'), "");
        CHECK(installed_check(&i).empty() && i.set_sha256 == sha('a') && i.code_sha256 == sha('b') && i.mod_code_sha256 == sha('c'));
    }
    {  // the hints are read leniently, never making a record "not installed"
        const std::string good = Built().to_json();
        Installed back;
        CHECK(installed_parse(Replace(good, "}", ",\"library_key\":\"XYZ\",\"full_build_s\":-4}"), &back) && back.library_key.empty() &&
              back.full_build_s == 0);
        CHECK(installed_parse(Replace(good, "}", ",\"library_key\":\"0123abcd\",\"full_build_s\":300}"), &back) &&
              back.library_key == "0123abcd" && back.full_build_s == 300);
        CHECK(back.to_json() == Replace(good, ",\"region\"", ",\"library_key\":\"0123abcd\",\"full_build_s\":300,\"region\""));
    }
    {  // the game's region: written every time; a record without one (every one written before the European game) is the
       // American game's; the European one is kept; any other region, or one that is not a string, is no record
        const std::string good = Built().to_json();
        const std::string before = Replace(good, ",\"region\":\"usa\"", "");
        CHECK(before.find("region") == std::string::npos);
        Installed back;
        CHECK(installed_parse(before, &back) && back.region == kUsa && back.to_json() == good);
        Installed eur = Built();
        eur.region = kEur;
        CHECK(eur.to_json() == Replace(good, "\"region\":\"usa\"", "\"region\":\"eur\""));
        CHECK(installed_parse(eur.to_json(), &back) && back.region == kEur && back.has_library);
        CHECK(Installed::fresh("beta", "1", "s", sha('a'), false, sha('b'), sha('c'), "").to_json().find(",\"region\":\"usa\"}") != std::string::npos);
        for (const std::string& bad : {Replace(good, "\"region\":\"usa\"", "\"region\":\"jpn\""), Replace(good, "\"region\":\"usa\"", "\"region\":\"\""),
                                       Replace(good, "\"region\":\"usa\"", "\"region\":\"USA\""), Replace(good, "\"region\":\"usa\"", "\"region\":1")}) {
            std::string why;
            const bool read = installed_parse(bad, &back, &why);
            if (read) std::printf("  (must be refused: %s)\n", bad.c_str());
            CHECK(!read && why.find("region") != std::string::npos);
        }
        // a change of region drops the library's record, the rest kept
        const Installed none = eur.without_library();
        CHECK(!none.has_library && none.library_id.empty() && none.library_code_sha256.empty() && none.library_key.empty() &&
              none.region == kEur && none.mod_code_sha256 == eur.mod_code_sha256 && installed_check(&eur).empty());
        Installed checked = none;
        CHECK(installed_check(&checked).empty());
        CHECK(library_state(&none, true, "tools-7", "tools-7", true) == Library::unknown);
    }
}

// ---- the editions table and the variants
static void editions_and_variants() {
    const Editions& e = editions();
    CHECK(!e.list.empty());
    if (e.list.empty()) return;
    const Edition& beta = e.list[0];
    CHECK(e.app_repository == pcrel::kAppRepository);  // (the one constant the program's own update reads is the table's too)
    CHECK(beta.id == "heavenfall_beta" && beta.repository == "popzol/4u-heavenfall-mod-beta");
    CHECK(beta.set_name(kUsa, false) == "HeavenfallBeta-android-USA.hfpatch" &&
          beta.set_name(kUsa, true) == "HeavenfallBeta-android-USA-XX.hfpatch");
    CHECK(beta.set_name(kUsa, true, "HUD80") == "HeavenfallBeta-android-USA-XX-HUD80.hfpatch");
    CHECK(beta.set_name(kUsa, false, "TwoScreens") == "HeavenfallBeta-android-USA-TwoScreens.hfpatch");
    CHECK(beta.shared_file == "HeavenfallBeta-3ds-shared.hfpack" && beta.wanted_names().size() == beta.sets.size() + 1);
    for (const char* v : {"HUD90", "HUD80", "HUD70", "HUD60", "HUD50", "TwoScreens"}) {
        CHECK(!beta.set_name(kUsa, false, v).empty() && !beta.set_name(kUsa, true, v).empty());
        CHECK(variant_known(v));
    }
    {  // the European game's sets: the American names with EUR, every variant (the 50 % HUD too) of both regions, and each
       // region's titles (the edition's own title and update_title stay the American ones, for the apps released before)
        CHECK(beta.set_name(kEur, false) == "HeavenfallBeta-android-EUR.hfpatch" &&
              beta.set_name(kEur, true) == "HeavenfallBeta-android-EUR-XX.hfpatch");
        CHECK(beta.set_name(kEur, true, "HUD80") == "HeavenfallBeta-android-EUR-XX-HUD80.hfpatch");
        CHECK(beta.set_name(kEur, false, "TwoScreens") == "HeavenfallBeta-android-EUR-TwoScreens.hfpatch");
        for (const char* region : {kUsa, kEur})
            for (const char* v : {"", "HUD90", "HUD80", "HUD70", "HUD60", "HUD50", "TwoScreens"})
                for (bool xx : {false, true}) {
                    const std::string name = beta.set_name(region, xx, v), up = region == std::string(kEur) ? "EUR" : "USA";
                    CHECK(name == "HeavenfallBeta-android-" + up + (xx ? "-XX" : "") + (*v ? std::string("-") + v : "") + ".hfpatch");
                }
        // and as many with Monster Hunter 4G's exclusives: never one of the names above
        for (const char* v : {"", "HUD90", "HUD80", "HUD70", "HUD60", "HUD50", "TwoScreens"})
            for (bool xx : {false, true})
                CHECK(beta.set_name(kEur, xx, v, true) == std::string("HeavenfallBeta-android-EUR") + (xx ? "-XX" : "") + "-4G" +
                                                              (*v ? std::string("-") + v : "") + ".hfpatch");
        const auto with_4g = std::count_if(beta.sets.begin(), beta.sets.end(), [](const auto& kv) {
            return kv.first.find("_4g") != std::string::npos && kv.second.find("-4G") != std::string::npos;
        });
        CHECK(with_4g == 28 && beta.sets.size() == 28 + 28);
        CHECK(beta.title == "0004000000126300" && beta.update_title == "0004000E00126300" && beta.titles.size() == 2);
        CHECK(beta.titles.size() == 2 && beta.titles[0].first == kUsa && beta.titles[0].second.first == "0004000000126300" &&
              beta.titles[0].second.second == "0004000E00126300");
        CHECK(beta.titles.size() == 2 && beta.titles[1].first == kEur && beta.titles[1].second.first == "0004000000126100" &&
              beta.titles[1].second.second == "0004000E00126100");
        // the region of a title: the game's or its update's, either region's; nothing else
        CHECK(region_of_title(0x0004000000126300ull) == kUsa && region_of_title(0x0004000E00126300ull) == kUsa);
        CHECK(region_of_title(0x0004000000126100ull) == kEur && region_of_title(0x0004000E00126100ull) == kEur);
        CHECK(region_of_title(0x000400000011D700ull).empty() && region_of_title(0x0004000000197100ull).empty() &&
              region_of_title(0x0004008C00126300ull).empty() && region_of_title(0).empty());
        CHECK(region_known(kUsa) && region_known(kEur) && !region_known("") && !region_known("jpn"));
        CHECK(region_save_title(kUsa) == "00126300" && region_save_title(kEur) == "00126100");
        CHECK(region_extdata(kUsa) == "00001263" && region_extdata(kEur) == "00001261");
        // a mod with a folder for each region: the player's game's first (the American one's was, whatever the game)
        const char* const of_eur[] = {"0004000000126100", "0004000e00126100", "0004000000126300", "0004000E00126300", "extras", "000400000011D700"};
        const char* const of_usa[] = {"0004000000126300", "0004000E00126300", "0004000000126100", "0004000E00126100", "extras", "000400000011D700"};
        for (int i = 1; i < 6; i++) {
            CHECK(mod_folder_rank(of_eur[i - 1], kEur) < mod_folder_rank(of_eur[i], kEur));
            CHECK(mod_folder_rank(of_usa[i - 1], kUsa) < mod_folder_rank(of_usa[i], kUsa));
        }
    }
    CHECK(variant_known("") && !variant_known("HUD40") && !variant_known("../x"));
    CHECK(variant_set_key("usa", true, "HUD80") == "usa_xx.HUD80" && variant_set_key("usa", false, "") == "usa");
    CHECK(variant_effective("HUD80", true) == "HUD80" && variant_effective("HUD80", false).empty() && variant_effective("", true).empty());
    hfopt::Options o;
    o.jukebox = false;
    CHECK(hfopt::variant(options_for_variant(o, "HUD70")) == "HUD70" && !options_for_variant(o, "HUD70").jukebox);
    CHECK(hfopt::variant(options_for_variant(o, "TwoScreens")) == "TwoScreens");
    CHECK(hfopt::variant(options_for_variant(options_for_variant(o, "HUD60"), "")).empty());
    {  // tables that are not right are refused, each with its reason
        const std::string app = "\"app\":{\"repository\":\"a/b\",\"apk\":\"x.apk\",\"release_file\":\"r.json\"}";
        const std::string ed = "{\"id\":\"e\",\"name\":\"E\",\"repository\":\"o/r\",\"title\":\"0004000000126300\","
                               "\"update_title\":\"0004000E00126300\",\"sets\":{\"usa\":\"s.hfpatch\"},\"release_file\":\"r.json\"}";
        Editions out;
        std::string why;
        CHECK(editions_parse("{\"format\":1," + app + ",\"editions\":[" + ed + "]}", &out, &why) && out.list.size() == 1);
        CHECK(out.list[0].shared_file.empty() && out.list[0].wanted_names().size() == 1 && out.list[0].titles.empty());
        const std::string titles = ",\"titles\":{\"usa\":{\"title\":\"0004000000126300\",\"update_title\":\"0004000e00126300\"}}";
        CHECK(editions_parse("{\"format\":1," + app + ",\"editions\":[" + Replace(ed, ",\"sets\"", titles + ",\"sets\"") + "]}", &out, &why) &&
              out.list[0].titles.size() == 1 && out.list[0].titles[0].second.second == "0004000E00126300");
        for (const std::string& bad_titles :
             {std::string(",\"titles\":[]"), std::string(",\"titles\":{\"usa\":\"0004000000126300\"}"),
              std::string(",\"titles\":{\"usa\":{\"title\":\"0004000000126300\"}}"),
              std::string(",\"titles\":{\"USA\":{\"title\":\"0004000000126300\",\"update_title\":\"0004000E00126300\"}}"),
              std::string(",\"titles\":{\"usa\":{\"title\":\"12\",\"update_title\":\"0004000E00126300\"}}")}) {
            const std::string bad = "{\"format\":1," + app + ",\"editions\":[" + Replace(ed, ",\"sets\"", bad_titles + ",\"sets\"") + "]}";
            const bool read = editions_parse(bad, &out, &why);
            if (read) std::printf("  (must be refused: %s)\n", bad.c_str());
            CHECK(!read && why.find("titles") != std::string::npos);
        }
        for (const std::string& bad :
             {std::string("{\"format\":2,") + app + ",\"editions\":[" + ed + "]}", "{\"format\":1," + app + ",\"editions\":[]}",
              "{\"format\":1," + app + ",\"editions\":[" + ed + "," + ed + "]}",
              "{\"format\":1," + app + ",\"editions\":[" + Replace(ed, "s.hfpatch", "../s") + "]}",
              "{\"format\":1," + app + ",\"editions\":[" + Replace(ed, "o/r", "o r") + "]}",
              "{\"format\":1," + app + ",\"editions\":[" + Replace(ed, "0004000000126300", "12") + "]}",
              "{\"format\":1," + app + ",\"editions\":[" + Replace(ed, ",\"release_file\"", ",\"shared_file\":\"s.hfpatch\",\"release_file\"") +
                  "]}"}) {
            const bool read = editions_parse(bad, &out, &why);
            if (read) std::printf("  (must be refused: %s)\n", bad.c_str());
            CHECK(!read && !why.empty());
        }
    }
}

// ---- the plan (UpdatePlan's decisions)
static void plans() {
    const pcrel::Asset set{"s.hfpatch", 3000 * 1024, sha('1'), "u"}, variant{"v.hfpatch", 1024, sha('2'), "u"},
        shared{"h.hfpack", 6000 * 1024, sha('3'), "u"};
    const Installed old = Installed::fresh("beta", "v0.3.0", "s.hfpatch", sha('a'), false, sha('b'), sha('c'), "");
    auto input = [&](const Installed* in, const char* tag) {
        PlanInput p;
        p.installed = in;
        p.has_release = tag != nullptr;
        p.latest_mod = tag ? tag : "";
        p.set_asset = &set;
        p.shared_asset = &shared;
        p.set_names_shared = true;
        return p;
    };
    auto kinds = [](const Plan& p) {
        std::string s;
        for (const PlanStep& st : p.list) s += std::string(s.empty() ? "" : " ") + step_name(st.kind);
        return s;
    };
    {  // nothing installed: the set, the shared file, the apply
        const Plan p = plan_make(input(nullptr, "v0.3.0"));
        CHECK(p.status == Plan::steps && kinds(p) == "set shared apply" && p.mod_target == "v0.3.0" && !p.xx && p.variant.empty());
        CHECK(p.list[0].weight_ms == 1000 && p.list[1].weight_ms == 2000);
        CHECK(p.permille(0, 0) == 0 && p.permille(1, 0) > p.permille(0, 1.0) - 1 && p.permille(2, 1.0) == 999 && p.permille(3, 0) == 1000);
    }
    CHECK(plan_make(input(&old, "v0.3.0")).status == Plan::up_to_date);       // the same version
    CHECK(plan_make(input(&old, "0.3")).status == Plan::up_to_date);          // (v0.3.0 and 0.3 are one version)
    CHECK(plan_make(input(&old, "v0.2.9")).status == Plan::up_to_date);       // an older release: kept
    CHECK(kinds(plan_make(input(&old, "v0.3.1"))) == "set shared apply");     // a newer one
    CHECK(plan_make(input(&old, nullptr)).status == Plan::up_to_date);        // offline: what is installed plays
    {
        Installed newer = old;
        newer.mh4g = true;
        newer.variant = "HUD70";
        PlanInput in = input(&newer, "v0.2.9");
        in.variant = newer.variant;
        in.variant_asset = &variant;  // the older release only has the ordinary HUD
        CHECK(plan_make(in).refusal == Refusal::older && plan_make(in).list.empty());
        in.mh4g = true;
        in.variant = "HUD80";
        CHECK(plan_make(in).refusal == Refusal::older);
        in.variant = newer.variant;
        in.force_mod = true;
        CHECK(plan_make(in).refusal == Refusal::older);
        in.latest_mod = "0.3";
        CHECK(kinds(plan_make(in)) == "set variant shared apply");
        in.has_release = in.force_mod = false;
        in.variant_asset = nullptr;
        CHECK(plan_make(in).status == Plan::up_to_date);
    }
    {
        PlanInput in = input(&old, nullptr);
        in.force_mod = true;
        CHECK(plan_make(in).status == Plan::refused && plan_make(in).refusal == Refusal::no_release);
        CHECK(plan_make(input(nullptr, nullptr)).refusal == Refusal::no_release);
    }
    {  // MH XX added or gone
        PlanInput in = input(&old, "v0.3.0");
        in.xx = true;
        const Plan p = plan_make(in);
        CHECK(p.status == Plan::steps && p.xx);
    }
    {  // MH4G's exclusives added, kept and gone: a difference over the default set, with the default options too
        PlanInput in = input(&old, "v0.3.0");
        in.mh4g = true;
        CHECK(plan_make(in).refusal == Refusal::no_set);
        in.variant_asset = &variant;
        const Plan p = plan_make(in);
        CHECK(p.status == Plan::steps && p.mh4g && kinds(p) == "set variant shared apply" && p.variant.empty());
        Installed with = old;
        with.mh4g = true;
        Installed back;
        CHECK(installed_parse(with.to_json(), &back) && back.mh4g && installed_parse(old.to_json(), &back) && !back.mh4g);
        CHECK(!installed_parse(Replace(with.to_json(), "\"mh4g\":true", "\"mh4g\":\"yes\""), &back));
        in.installed = &with;
        CHECK(plan_make(in).status == Plan::up_to_date);
        const Plan gone = plan_make(input(&with, "v0.3.0"));
        CHECK(gone.status == Plan::steps && !gone.mh4g && kinds(gone) == "set shared apply");
        in = input(&with, nullptr);
        in.mh4g = true;
        CHECK(plan_make(in).status == Plan::up_to_date);  // (offline: what is installed plays)
    }
    {  // another variant: its set after the default's, when the release carries it; else the default
        PlanInput in = input(&old, "v0.3.0");
        in.variant = "HUD80";
        in.variant_asset = &variant;
        const Plan p = plan_make(in);
        CHECK(p.status == Plan::steps && kinds(p) == "set variant shared apply" && p.variant == "HUD80");
        in.variant_asset = nullptr;
        CHECK(plan_make(in).refusal == Refusal::options);
        Installed hud = old.applied("v0.3.0", "s.hfpatch", sha('a'), false, sha('b'), sha('c'), "HUD80");
        PlanInput back = input(&hud, "v0.3.0");
        CHECK(kinds(plan_make(back)) == "set shared apply" && plan_make(back).variant.empty());  // (back to the default)
    }
    {  // what the release lacks
        PlanInput in = input(nullptr, "v0.3.0");
        in.set_asset = nullptr;
        CHECK(plan_make(in).refusal == Refusal::no_set);
        in = input(nullptr, "v0.3.0");
        in.shared_asset = nullptr;
        CHECK(plan_make(in).refusal == Refusal::no_shared);
        in = input(nullptr, "latest");
        CHECK(plan_make(in).refusal == Refusal::bad_tag);
        in = input(&old, "v0.3.0");
        in.force_mod = true;
        CHECK(kinds(plan_make(in)) == "set shared apply");
    }
}

// ---- the mod's code (ModCode's lines, computed here from the fixtures' expected tree)
static void mod_code(const fs::path& work) {
    const fs::path mod = work / "modcode" / "Heavenfall";
    std::string digest;
    CHECK(!mod_code_digest(mod.string(), &digest));  // (no folder)
    Spit(mod / "exheader.bin", "EXH");
    CHECK(!mod_code_digest(mod.string(), &digest));  // (no exefs/code.bin: not a mod)
    Spit(mod / "exefs" / "code.bin", "CODE");
    Spit(mod / "romfs" / "data" / "a.arc", "data");
    Spit(mod / "romfs" / "packs" / "p.pack", "PACK");
    Spit(mod / "mod_settings_rows.json", "{}");
    Spit(mod / "extra" / "mod_settings_rows.json", "[]");
    const std::string expect_lines = "file exefs/code.bin 4 " + ShaOf("CODE", work / "s1") + "\n" + "file exheader.bin 3 " +
                                     ShaOf("EXH", work / "s2") + "\n" + "file extra/mod_settings_rows.json 2 " +
                                     ShaOf("[]", work / "s3") + "\n" + "file romfs/packs/p.pack 4 " + ShaOf("PACK", work / "s4") + "\n";
    CHECK(mod_code_digest(mod.string(), &digest) && digest == ShaOf(expect_lines, work / "s5"));
    const std::string before = digest;
    Spit(mod / "romfs" / "data" / "a.arc", "other data");  // (the game's data is not code)
    Spit(mod / "mod_settings_rows.json", "{\"x\":1}");
    CHECK(mod_code_digest(mod.string(), &digest) && digest == before);
    Spit(mod / "romfs" / "packs" / "p.pack", "PACK2");
    CHECK(mod_code_digest(mod.string(), &digest) && digest != before);
}

// ---- the swap
static void swaps(const fs::path& work) {
    const fs::path mods = work / "swap";
    const Swap s{(mods / "Heavenfall").string(), (mods / ".heavenfall-staging").string(), (mods / ".heavenfall-old").string()};
    Spit(mods / "Heavenfall" / "v.txt", "1");
    CHECK(swap_begin(s) && fs::is_directory(s.staging) && fs::is_empty(s.staging));
    Spit(fs::path(s.staging) / "v.txt", "2");
    CHECK(swap_commit(s) && Slurp(mods / "Heavenfall" / "v.txt") == "2" && !fs::exists(s.staging) && !fs::exists(s.old));
    // cut after the old one was set aside: it is put back
    fs::rename(s.installed, s.old);
    Recovery r;
    CHECK(swap_recover(s, &r) && r == Recovery::old_restored && Slurp(mods / "Heavenfall" / "v.txt") == "2");
    // cut after the new one was in place: the old one goes
    Spit(fs::path(s.old) / "v.txt", "1");
    CHECK(swap_recover(s, &r) && r == Recovery::old_removed && !fs::exists(s.old));
    CHECK(swap_recover(s, &r) && r == Recovery::nothing);
    // a first install (no mod before), and a discarded staging folder
    fs::remove_all(s.installed);
    CHECK(swap_begin(s));
    Spit(fs::path(s.staging) / "v.txt", "3");
    CHECK(swap_commit(s) && Slurp(mods / "Heavenfall" / "v.txt") == "3");
    CHECK(swap_begin(s));
    swap_discard(s);
    CHECK(!fs::exists(s.staging) && Slurp(mods / "Heavenfall" / "v.txt") == "3");
    CHECK(!swap_commit(s));  // (no staging folder: nothing to put in place)
}

// ---- the save's copy, the flags, load_order.txt
static const std::string ZEROS = "00000000000000000000000000000000";
static std::string SampleRecord(unsigned size, char tag);
static fs::path SdmcOf(const fs::path& root) { return root / "sdmc" / "Nintendo 3DS" / ZEROS / ZEROS; }
static void MakeSave(const fs::path& root, const std::string& system) {
    const fs::path sd = SdmcOf(root);
    Spit(sd / "title" / "00040000" / "00126300" / "data" / "00000001" / "system", system);
    Spit(sd / "title" / "00040000" / "00126300" / "data" / "00000001.metadata", "meta");
    Spit(sd / "extdata" / "00000000" / "00001263" / "user" / "card", "ext");
}
static void backups_flags_order(const fs::path& work) {
    const fs::path root = work / "saves", dir = work / "backups" / "update";
    std::string error;
    CHECK(backup_make(dir.string(), (work / "nosave").string(), "v1", "1.0", 1700000000000LL, &error).empty() && error.empty());
    MakeSave(root, SampleRecord(512,'A'));
    const std::string first = backup_make(dir.string(), root.string(), "v0.3.3", "1.1.2", 1700000000000LL, &error);
    CHECK(!first.empty() && error.empty());
    CHECK(Slurp(fs::path(first) / "00126300" / "data" / "system") == SampleRecord(512,'A'));
    CHECK(Slurp(fs::path(first) / "00126300" / "00000001.metadata") == "meta");
    CHECK(Slurp(fs::path(first) / "00126300" / "extdata" / "user" / "card") == "ext");
    const std::string name = fs::path(first).filename().string();
    CHECK(name.find("_mod-v0.3.3_app-1.1.2") != std::string::npos && name.size() == 19 + std::string("_mod-v0.3.3_app-1.1.2").size());
    CHECK(Slurp(dir / "latest.txt") == name && backup_expected(dir.string()) == first);
    CHECK(Slurp(fs::path(first) / ".heavenfall-update-backup").rfind("heavenfall-update-backup 1\nfolder=" + name + "\nmod=v0.3.3\n", 0) == 0);
    // the next copy takes its place (one kept), the same second gets -2
    MakeSave(root, SampleRecord(512,'B'));
    const std::string second = backup_make(dir.string(), root.string(), "v0.3.3", "1.1.2", 1700000000000LL, &error);
    CHECK(!second.empty() && second != first && !fs::exists(first) && Slurp(fs::path(second) / "00126300" / "data" / "system") == SampleRecord(512,'B'));
    CHECK(fs::path(second).filename().string() == name + "-2");
    // a pointer to a folder that is not a copy of ours: that folder is never deleted
    fs::create_directories(dir / "mine");
    Spit(dir / "latest.txt", "mine");
    CHECK(backup_expected(dir.string()).empty());
    CHECK(!backup_make(dir.string(), root.string(), "a b/c", "", 1700000100000LL, &error).empty() && fs::exists(dir / "mine"));
    CHECK(backup_clean("a b/c") == "a_b_c" && backup_clean("") == "unknown" && backup_clean("v1.2-x_y") == "v1.2-x_y");

    // the flag files: only into the extdata user/ folders that are there
    hfopt::Options o;
    o.layered_gear = false, o.scene_skip = false, o.skip_intro = true, o.cheats = true;
    const auto opt = option_bytes(o), cheat = cheat_bytes(true);
    CHECK(opt[0] == 'H' && opt[1] == 'F' && opt[2] == 'O' && opt[3] == 'P' && opt[4] == 1 && opt[8] == (0x01 | 0x80) && opt[12] == 1);
    CHECK(cheat[0] == 'H' && cheat[3] == 'H' && cheat[8] == 1 && cheat[12] == 0 && cheat_bytes(false)[8] == 0);
    CHECK(option_bytes(hfopt::Options())[8] == 0 && option_bytes(hfopt::Options())[12] == 0);
    const fs::path user = SdmcOf(root) / "extdata" / "00000000" / "00001263" / "user";
    Spit(user / "hfoption", std::string(40, 'x'));  // (a longer file is cut to 16 bytes)
    CHECK(write_flags(root.string(), o) == 1);
    CHECK(Slurp(user / "hfoption") == std::string(opt.begin(), opt.end()) && Slurp(user / "hfcheat").size() == 16);
    CHECK(!fs::exists(SdmcOf(root) / "extdata" / "00000000" / "00001261"));
    CHECK(write_flags("", o) == 0);

    // a new port's first session (the audit's P8): the game makes the extdata's user/ folder during its first boot, after
    // the program wrote its flags, so they wait in the extdata's hf_seed/ folder and the extdata service copies them into
    // user/ as it makes it (the break: the game read no file and played the Beta's defaults, Skip the prologue and the
    // cheats the installer chose lost, for the whole session)
    {
        const fs::path fresh = work / "fresh_save";
        const fs::path ext = SdmcOf(fresh) / "extdata" / "00000000" / "00001263";
        CHECK(extdata_id_of_title(0x0004000000126300ULL) == "00001263" && extdata_id_of_title(0x0004000000126100ULL) == "00001261");
        CHECK(extdata_id_of_title(0).empty());
        CHECK(write_flags(fresh.string(), o) == 0 && !fs::exists(ext));    // (no title: nothing is made, as before)
        CHECK(write_flags(fresh.string(), o, "00001263") == 1);
        CHECK(!fs::exists(ext / "user") && Slurp(ext / "hf_seed" / "hfoption") == std::string(opt.begin(), opt.end()));
        CHECK(Slurp(ext / "hf_seed" / "hfcheat").size() == 16 && !fs::exists(SdmcOf(fresh) / "extdata" / "00000000" / "00001261"));
        // the service makes user/ and applies the seed: both files in it, the seed gone, what was there kept
        fs::create_directories(ext / "user");
        Spit(ext / "user" / "hfcheat", "the game's own");
        CHECK(mh4n::fs::ApplyExtDataSeed(ext) == 1);                          // (hfoption copied, hfcheat kept)
        CHECK(Slurp(ext / "user" / "hfoption") == std::string(opt.begin(), opt.end()) && Slurp(ext / "user" / "hfcheat") == "the game's own");
        CHECK(!fs::exists(ext / "hf_seed") && mh4n::fs::ApplyExtDataSeed(ext) == 0);   // (no seed: nothing to do)
        // a second session, the folder is there: written into user/ and a seed left behind goes
        Spit(ext / "hf_seed" / "hfoption", "old");
        CHECK(write_flags(fresh.string(), o, "00001263") == 1 && !fs::exists(ext / "hf_seed"));
        CHECK(Slurp(ext / "user" / "hfoption") == std::string(opt.begin(), opt.end()) && Slurp(ext / "user" / "hfcheat").size() == 16);
    }

    // load_order.txt: the mod kept on, nothing else touched
    const fs::path mods = work / "order";
    CHECK(keep_mod_on(mods.string()));  // (no file: all on)
    Spit(mods / "load_order.txt", "# Written by the app\nOther\n# off: Heavenfall\n# off: Tweak\n");
    CHECK(keep_mod_on(mods.string()) && Slurp(mods / "load_order.txt") == "# Written by the app\nOther\nHeavenfall\n# off: Tweak\n");
}

// ---- the save when the game's region changes (save_move_for_region): synthetic save trees, never a player's
static fs::path DataOf(const fs::path& root, const std::string& region) {
    return SdmcOf(root) / "title" / "00040000" / region_save_title(region) / "data" / "00000001";
}
static fs::path MetaOf(const fs::path& root, const std::string& region) {
    return SdmcOf(root) / "title" / "00040000" / region_save_title(region) / "data" / "00000001.metadata";
}
static fs::path ExtOf(const fs::path& root, const std::string& region) {
    return SdmcOf(root) / "extdata" / "00000000" / region_extdata(region);
}
// The same in a change of region's copy (their paths from the SD card's Nintendo 3DS/<id0>/<id1>/ folder)
static fs::path CopyData(const fs::path& copy, const std::string& region) {
    return copy / "title" / "00040000" / region_save_title(region) / "data" / "00000001";
}
static fs::path CopyMeta(const fs::path& copy, const std::string& region) {
    return copy / "title" / "00040000" / region_save_title(region) / "data" / "00000001.metadata";
}
static fs::path CopyExt(const fs::path& copy, const std::string& region) {
    return copy / "extdata" / "00000000" / region_extdata(region);
}
// A save of `region`: its system file, `hunters` hunter files (user1...) of 100 bytes, an empty user3 slot, its
// .metadata and its extdata, each holding `tag`
static void RegionSave(const fs::path& root, const std::string& region, const std::string& tag, int hunters) {
    Spit(DataOf(root, region) / "system", "system " + tag);
    for (int u = 1; u <= hunters; u++) Spit(DataOf(root, region) / ("user" + std::to_string(u)), std::string(100, 'h') + tag);
    Spit(DataOf(root, region) / "user3", "");
    Spit(MetaOf(root, region), "meta " + tag);
    Spit(ExtOf(root, region) / "user" / "cardbox", "ext " + tag);
}
static int Count(const fs::path& dir) {
    std::error_code ec;
    int n = 0;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) n++;
    return n;
}
// No "<place>.region-replaced" left anywhere in the save tree
static bool NoAside(const fs::path& root) {
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
        if (it->path().filename().string().find(".region-replaced") != std::string::npos) return false;
    return true;
}
static void region_saves(const fs::path& work) {
    const int64_t t = 1700000000000LL;
    {  // a save with hunters: a hunter file with bytes (an empty slot is none)
        const fs::path root = work / "rs_hunters";
        CHECK(!save_has_hunters(root.string(), kUsa));
        Spit(DataOf(root, kUsa) / "system", "s");
        Spit(DataOf(root, kUsa) / "user2", "");
        CHECK(!save_has_hunters(root.string(), kUsa));
        Spit(DataOf(root, kUsa) / "user2", "x");
        CHECK(save_has_hunters(root.string(), kUsa) && !save_has_hunters(root.string(), kEur) && !save_has_hunters("", kUsa));
    }
    {  // 1. the new region has no save with hunters: the copy of both first, then the old region's save and extdata move
        const fs::path root = work / "rs_move", backups = work / "rs_move_backups" / "region";
        RegionSave(root, kUsa, "A", 2);
        Spit(ExtOf(root,kUsa)/"user/hfkeep100","partial");
        Spit(ExtOf(root,kUsa)/"user/hfkeep102","archive");
        Spit(DataOf(root, kEur) / "system", "system E");  // (the European game started once: no hunter yet)
        Spit(ExtOf(root, kEur) / "user" / "hfoption", "flags E");
        Spit(SdmcOf(root) / "title" / "00040000" / "0004008c" / "keep.txt", "another title");  // (never touched)
        const SaveMoveResult r = save_move_for_region(root.string(), backups.string(), kUsa, kEur, t);
        CHECK(r.what == SaveMove::moved && !r.backup.empty() && r.line.find("moved") != std::string::npos);
        // the European places hold the American save, byte for byte; the American places are empty
        CHECK(Slurp(DataOf(root, kEur) / "system") == "system A" && Slurp(DataOf(root, kEur) / "user1") == std::string(100, 'h') + "A");
        CHECK(Slurp(DataOf(root, kEur) / "user2") == std::string(100, 'h') + "A" && fs::exists(DataOf(root, kEur) / "user3"));
        CHECK(Slurp(MetaOf(root, kEur)) == "meta A" && Slurp(ExtOf(root, kEur) / "user" / "cardbox") == "ext A");
        CHECK(Slurp(ExtOf(root,kEur)/"user/hfkeep100")=="partial" && Slurp(ExtOf(root,kEur)/"user/hfkeep102")=="archive");
        CHECK(!fs::exists(ExtOf(root, kEur) / "user" / "hfoption"));
        CHECK(!fs::exists(DataOf(root, kUsa)) && !fs::exists(MetaOf(root, kUsa)) && !fs::exists(ExtOf(root, kUsa)));
        CHECK(save_has_hunters(root.string(), kEur) && !save_has_hunters(root.string(), kUsa));
        CHECK(NoAside(root) && Slurp(SdmcOf(root) / "title" / "00040000" / "0004008c" / "keep.txt") == "another title");
        // the copy: both regions' save folders and extdata as they were, under their paths from the save root
        const fs::path copy = r.backup;
        std::error_code ec;
        CHECK(fs::equivalent(copy.parent_path(), backups, ec) && copy.filename().string().size() == 19 && Count(backups) == 1);
        CHECK(Slurp(CopyData(copy, kUsa) / "system") == "system A" && Slurp(CopyData(copy, kUsa) / "user1") == std::string(100, 'h') + "A");
        CHECK(Slurp(CopyMeta(copy, kUsa)) == "meta A" && Slurp(CopyExt(copy, kUsa) / "user" / "cardbox") == "ext A");
        CHECK(Slurp(CopyExt(copy,kUsa)/"user/hfkeep100")=="partial" && Slurp(CopyExt(copy,kUsa)/"user/hfkeep102")=="archive");
        CHECK(Slurp(CopyData(copy, kEur) / "system") == "system E" && Slurp(CopyExt(copy, kEur) / "user" / "hfoption") == "flags E");
        CHECK(!fs::exists(fs::path(copy) / "title" / "00040000" / "0004008c"));
        // and back: the American game has none now, so it moves back; a second copy in the same second is -2
        const SaveMoveResult back = save_move_for_region(root.string(), backups.string(), kEur, kUsa, t);
        CHECK(back.what == SaveMove::moved && fs::path(back.backup).filename().string() == fs::path(r.backup).filename().string() + "-2");
        CHECK(Slurp(DataOf(root, kUsa) / "system") == "system A" && Slurp(MetaOf(root, kUsa)) == "meta A" && !fs::exists(DataOf(root, kEur)));
        CHECK(Slurp(CopyData(back.backup, kEur) / "user1") == std::string(100, 'h') + "A" && NoAside(root));
    }
    {  // 2. both have a save with hunters: nothing moves, no copy, the notice says how to bring one into the other
        const fs::path root = work / "rs_both", backups = work / "rs_both_backups" / "region";
        RegionSave(root, kUsa, "A", 1);
        RegionSave(root, kEur, "E", 3);
        const SaveMoveResult r = save_move_for_region(root.string(), backups.string(), kUsa, kEur, t);
        CHECK(r.what == SaveMove::both_kept && r.backup.empty() && !fs::exists(backups));
        CHECK(Slurp(DataOf(root, kUsa) / "system") == "system A" && Slurp(DataOf(root, kEur) / "system") == "system E");
        CHECK(Slurp(ExtOf(root, kUsa) / "user" / "cardbox") == "ext A" && Slurp(ExtOf(root, kEur) / "user" / "cardbox") == "ext E");
    }
    {  // 3. the old region has no save (none, or no hunter in it): nothing; nor for the same region or no region
        const fs::path root = work / "rs_none", backups = work / "rs_none_backups" / "region";
        CHECK(save_move_for_region(root.string(), backups.string(), kUsa, kEur, t).what == SaveMove::nothing);
        RegionSave(root, kUsa, "A", 0);
        RegionSave(root, kEur, "E", 0);
        CHECK(save_move_for_region(root.string(), backups.string(), kUsa, kEur, t).what == SaveMove::nothing);
        CHECK(Slurp(DataOf(root, kUsa) / "system") == "system A" && Slurp(DataOf(root, kEur) / "system") == "system E");
        RegionSave(root, kUsa, "A", 1);
        CHECK(save_move_for_region(root.string(), backups.string(), kUsa, kUsa, t).what == SaveMove::nothing);
        CHECK(save_move_for_region(root.string(), backups.string(), "", kEur, t).what == SaveMove::nothing);
        CHECK(save_move_for_region(root.string(), backups.string(), kUsa, "jpn", t).what == SaveMove::nothing);
        CHECK(save_move_for_region("", backups.string(), kUsa, kEur, t).what == SaveMove::nothing);
        CHECK(!fs::exists(backups) && Slurp(DataOf(root, kUsa) / "user1") == std::string(100, 'h') + "A");
    }
    {  // a move cut short (a file of the old extdata held open: its folder cannot move): everything put back, the copy kept
        const fs::path root = work / "rs_cut", backups = work / "rs_cut_backups" / "region";
        RegionSave(root, kUsa, "A", 1);
        Spit(DataOf(root, kEur) / "system", "system E");
        Spit(MetaOf(root, kEur), "meta E");
        Spit(ExtOf(root, kEur) / "user" / "cardbox", "ext E");
        std::FILE* held = _wfopen((ExtOf(root, kUsa) / "user" / "cardbox").wstring().c_str(), L"rb");
        CHECK(held != nullptr);
        const SaveMoveResult r = save_move_for_region(root.string(), backups.string(), kUsa, kEur, t);
        if (held != nullptr) std::fclose(held);
        CHECK(r.what == SaveMove::failed && !r.backup.empty() && r.line.find("put back") != std::string::npos);
        CHECK(Slurp(DataOf(root, kUsa) / "system") == "system A" && Slurp(MetaOf(root, kUsa)) == "meta A" &&
              Slurp(ExtOf(root, kUsa) / "user" / "cardbox") == "ext A");
        CHECK(Slurp(DataOf(root, kEur) / "system") == "system E" && Slurp(MetaOf(root, kEur)) == "meta E" &&
              Slurp(ExtOf(root, kEur) / "user" / "cardbox") == "ext E" && !fs::exists(DataOf(root, kEur) / "user1"));
        CHECK(NoAside(root) && Slurp(CopyData(r.backup, kUsa) / "system") == "system A");
    }
    {  // B509: a start ended after the extdata and the .metadata went and before the save's folder did: the next start (the
       // old region still has its hunters) finishes the move and keeps what already reached the new places
        const fs::path root = work / "rs_resume", backups = work / "rs_resume_backups" / "region";
        RegionSave(root, kUsa, "A", 1);
        Spit(ExtOf(root, kEur) / "user" / "cardbox", "ext A");  // (moved before the cut)
        Spit(MetaOf(root, kEur), "meta A");
        fs::remove_all(ExtOf(root, kUsa));
        fs::remove(MetaOf(root, kUsa));
        const SaveMoveResult r = save_move_for_region(root.string(), backups.string(), kUsa, kEur, t);
        CHECK(r.what == SaveMove::moved && Slurp(DataOf(root, kEur) / "user1") == std::string(100, 'h') + "A");
        CHECK(Slurp(MetaOf(root, kEur)) == "meta A" && Slurp(ExtOf(root, kEur) / "user" / "cardbox") == "ext A");
        CHECK(!fs::exists(DataOf(root, kUsa)) && NoAside(root));
    }
    {  // B509: the move's order: a save folder that cannot move (a hunter file held open) is the last step, so the extdata
       // and the .metadata that went before it come back, and the old region keeps everything
        const fs::path root = work / "rs_order", backups = work / "rs_order_backups" / "region";
        RegionSave(root, kUsa, "A", 1);
        std::FILE* held = _wfopen((DataOf(root, kUsa) / "user1").wstring().c_str(), L"rb");
        CHECK(held != nullptr);
        const SaveMoveResult r = save_move_for_region(root.string(), backups.string(), kUsa, kEur, t);
        if (held != nullptr) std::fclose(held);
        CHECK(r.what == SaveMove::failed && r.line.find("everything put back") != std::string::npos);
        CHECK(Slurp(MetaOf(root, kUsa)) == "meta A" && Slurp(ExtOf(root, kUsa) / "user" / "cardbox") == "ext A");
        CHECK(!fs::exists(ExtOf(root, kEur)) && !fs::exists(MetaOf(root, kEur)) && NoAside(root));
        CHECK(save_move_notice(SaveMove::failed_split, kEur, false).find("nor all put back: a copy of both") != std::string::npos);
        CHECK(save_move_notice(SaveMove::failed_split, kEur, true).find("hay una copia de las dos") != std::string::npos);
    }
    {  // the notices, as the batch's contract words them; none for nothing
        CHECK(save_move_notice(SaveMove::moved, kEur, false) == "Your save moved to the European game (a copy is in save_backups/region).");
        CHECK(save_move_notice(SaveMove::moved, kEur, true) == "Tu partida pasó al juego europeo (hay una copia en save_backups/region).");
        CHECK(save_move_notice(SaveMove::moved, kUsa, false) == "Your save moved to the American game (a copy is in save_backups/region).");
        CHECK(save_move_notice(SaveMove::moved, kUsa, true) == "Tu partida pasó al juego americano (hay una copia en save_backups/region).");
        CHECK(save_move_notice(SaveMove::both_kept, kEur, false) ==
              "Each game keeps its own save; System, Your game, Import brings one into the other.");
        CHECK(save_move_notice(SaveMove::both_kept, kUsa, true) == "Cada juego conserva su partida; Sistema, Tu partida, Importar lleva una al otro.");
        CHECK(save_move_notice(SaveMove::failed, kEur, false).find("could not be moved to the European game") != std::string::npos);
        CHECK(save_move_notice(SaveMove::failed, kEur, true).find("sigue en el juego americano") != std::string::npos);
        CHECK(save_move_notice(SaveMove::nothing, kEur, false).empty());
    }
}

// ---- --mount's arguments
static void arguments() {
    MountArgs m;
    std::string why;
    CHECK(mount_args({"--mount", "--game-folder", "G"}, &m, &why) && m.game_folder == "G" && !m.has_variant && !m.has_xx);
    CHECK(mount_args({"--mount", "--game-folder", "G", "--variant", "", "--xx", "X.3ds"}, &m, &why) && m.has_variant &&
          m.variant.empty() && m.xx == "X.3ds");
    CHECK(mount_args({"--mount", "--variant", "TwoScreens", "--game-folder", "G"}, &m, &why) && m.variant == "TwoScreens");
    CHECK(!mount_args({"--mount"}, &m, &why) && !why.empty());
    CHECK(!mount_args({"--mount", "--game-folder"}, &m, &why));
    CHECK(!mount_args({"--mount", "--game-folder", "G", "--variant", "HUD40"}, &m, &why));
    CHECK(!mount_args({"--mount", "--game-folder", "G", "--xx"}, &m, &why));
    CHECK(mount_args({"--mount", "--game-folder", "G", "--mh4g", "4G.3ds"}, &m, &why) && m.has_mh4g && m.mh4g == "4G.3ds" && !m.has_xx);
    CHECK(!mount_args({"--mount", "--game-folder", "G", "--mh4g"}, &m, &why));
    CHECK(!mount_args({"--mount", "--game-folder", "G", "--other"}, &m, &why));
}

// One program at a time (the audit's F1): the lock the window, --mount, --import-save and --undo-import hold
static void run_lock(const fs::path& work) {
    const std::string dir = (work / "lock_home" / "heavenfall").string();
    RunLock a, b;
    CHECK(a.take(dir, 0) && a.held());
    CHECK(!b.take(dir, 150) && !b.held());  // (held by another: refused after the wait)
    a.release();
    CHECK(b.take(dir, 0) && b.held());
    // the one who has it lets go meanwhile: the wait ends with the lock taken
    std::thread later([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(400));
        b.release();
    });
    RunLock c;
    const auto t0 = std::chrono::steady_clock::now();
    CHECK(c.take(dir, 10000) && c.held());
    CHECK(std::chrono::steady_clock::now() - t0 >= std::chrono::milliseconds(250));
    later.join();
    c.release();
    CHECK(!fs::exists(fs::path(dir) / ".running"));  // (it goes with its holder)
    // a folder that cannot be written has no lock to take: the program is not kept from playing by it
    Spit(work / "a_file", "x");
    RunLock d;
    CHECK(d.take((work / "a_file" / "heavenfall").string(), 0) && !d.held());
    CHECK(!running_text(false).empty() && running_text(false) != running_text(true));
    CHECK(running_text(true).find("ciérralo") != std::string::npos && running_text(false).find("close it") != std::string::npos);
    CHECK(kExitRunning == 3);
    CHECK(needs_newer_program_text(false).find("MH4UHeavenfallPC.exe") != std::string::npos &&
          needs_newer_program_text(true).find("MH4UHeavenfallPC.exe") != std::string::npos &&
          needs_newer_program_text(true) != needs_newer_program_text(false));
}

// This program again as the desktop starts one (`--log-child`, below), with no standard handles
static int LogChild(const char* home, const char* how) {
    if (log_open(home, std::string(how) == "append") == nullptr) return 1;
    std::fprintf(stderr, "before\n");
    static const char report[] = "*** the report\n";
    (void)!_write(2, report, sizeof report - 1);
    std::fprintf(stderr, "after\n");
    return 0;
}
static bool RunLogChild(const fs::path& home, const wchar_t* how) {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --log-child \"" + home.wstring() + L"\" " + how;
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;  // (all three null)
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false;
    DWORD code = 1;
    if (WaitForSingleObject(pi.hProcess, 20000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code == 0;
}

// The small things of the audit: what the game folder's mods/ sync may touch, log.txt after the program's own update, the
// library for the mod on the disk, a junction in a folder the program deletes
static void small_things(const fs::path& work) {
    CHECK(!sync_may_touch("Heavenfall") && !sync_may_touch("heavenfall") && !sync_may_touch(".sync") && !sync_may_touch("") &&
          !sync_may_touch("a/b") && sync_may_touch("Some Mod") && sync_may_touch("Heavenfall 2"));
    {  // the installer's language (MH4UHF_LANG) wins over the program's own, in the command-line modes
        _putenv_s("MH4UHF_LANG", "es");
        CHECK(cli_language(false));
        _putenv_s("MH4UHF_LANG", "EN");
        CHECK(!cli_language(true));
        _putenv_s("MH4UHF_LANG", "fr");
        CHECK(cli_language(true) && !cli_language(false));
        _putenv_s("MH4UHF_LANG", "");
        CHECK(cli_language(true) && !cli_language(false));
    }
    {  // log.txt: a normal start rotates (log_prev.txt, log_prev2.txt); the program started by its update goes on in the old one
        const fs::path home = work / "log_home";
        Spit(home / "log.txt", "the old run");
        Spit(home / "log_prev.txt", "the one before");
        CHECK(std::wstring(log_rotate(home.string(), true)) == L"a" && Slurp(home / "log.txt") == "the old run" && !fs::exists(home / "log_prev2.txt"));
        CHECK(std::wstring(log_rotate(home.string(), false)) == L"w");
        CHECK(!fs::exists(home / "log.txt") && Slurp(home / "log_prev.txt") == "the old run" && Slurp(home / "log_prev2.txt") == "the one before");
        CHECK(std::wstring(log_rotate(home.string(), true)) == L"w");  // (no old log to go on in: a new one)
    }
    {  // a crash's report, written to descriptor 2, is in log.txt between the lines before and after it, in the program
        // as the desktop starts it (no standard handles: stderr then gets another descriptor), a new log and one gone on in
        const fs::path home = work / "log_crash";
        fs::create_directories(home);
        CHECK(RunLogChild(home, L"new") && Slurp(home / "log.txt") == "before\r\n*** the report\r\nafter\r\n");
        CHECK(RunLogChild(home, L"append") &&
              Slurp(home / "log.txt") == "before\r\n*** the report\r\nafter\r\nbefore\r\n*** the report\r\nafter\r\n");
    }
    {  // the library is for the mod on the disk, not only the one the record names
        Installed in = Built();  // (library_code_sha256 == mod_code_sha256)
        const std::string same = in.library_code_sha256, other = sha('9');
        CHECK(library_state(&in, true, "tools-7", "tools-7", true, &same) == Library::good);
        CHECK(library_state(&in, true, "tools-7", "tools-7", true, nullptr) == Library::good);
        CHECK(library_state(&in, true, "tools-7", "tools-7", true, &other) == Library::other_mod);
        const std::string none;  // (the mod's folder has no code)
        CHECK(library_state(&in, true, "tools-7", "tools-7", true, &none) == Library::other_mod);
    }
    {  // a junction inside a folder the program deletes is removed as a link: libc++'s remove_all would delete its target
        const fs::path mods = work / "junction", outside = work / "junction_target";
        Spit(outside / "keep.txt", "the player's own");
        Spit(mods / "Heavenfall" / "v.txt", "1");
        const Swap s{(mods / "Heavenfall").string(), (mods / ".heavenfall-staging").string(), (mods / ".heavenfall-old").string()};
        fs::create_directories(s.staging);
        const std::string cmd = "cmd /c mklink /J \"" + (fs::path(s.staging) / "link").make_preferred().string() + "\" \"" +
                                fs::path(outside).make_preferred().string() + "\" > nul";
        if (std::system(cmd.c_str()) != 0 || !fs::exists(fs::path(s.staging) / "link" / "keep.txt")) {
            std::printf("  (no junction could be made here: junction test skipped)\n");
        } else {
            CHECK(swap_begin(s));  // (the staging folder deleted, made again)
            CHECK(Slurp(outside / "keep.txt") == "the player's own" && fs::is_empty(s.staging));
        }
    }
}

// ---- the update over the applier's fixtures, served as a release
static const std::string REPO = "popzol/4u-heavenfall-mod-beta";
struct Served {
    std::string name, file;
};
static std::string Expected(const fs::path& fixtures, const std::string& what) {
    std::istringstream in(Slurp(fixtures / "expected.txt"));
    std::string line;
    while (std::getline(in, line))
        if (line.rfind("code " + what + " ", 0) == 0) return line.substr(6 + what.size(), 64);
    return "";
}
// The release `tag` on the server: the API's answer and each file under its download address
static void Publish(TestServer& server, const fs::path& fixtures, const std::string& tag, const std::vector<Served>& files) {
    std::string assets;
    for (const Served& f : files) {
        const std::string data = Slurp(fixtures / f.file);
        const std::string u = "https://github.com/" + REPO + "/releases/download/" + tag + "/" + f.name;
        assets += std::string(assets.empty() ? "" : ", ") + "{\"name\": \"" + f.name + "\", \"size\": " + std::to_string(data.size()) +
                  ", \"digest\": \"sha256:" + Sha(fixtures / f.file) + "\", \"browser_download_url\": \"" + u + "\"}";
        server.route("/github/" + REPO + "/releases/download/" + tag + "/" + f.name).body = data;
    }
    server.route("/api/repos/" + REPO + "/releases/latest").body = "{\"tag_name\": \"" + tag + "\", \"assets\": [" + assets + "]}";
}
struct Captured : Report {
    std::vector<std::string> stages;
    int last = -1;
    void stage(const char* word, const std::string&) override { stages.push_back(word); }
    void progress(int permille) override { last = permille; }
};
static std::string Joined(const std::vector<std::string>& v) {
    std::string s;
    for (const std::string& x : v) s += (s.empty() ? "" : " ") + x;
    return s;
}

static void updates(const fs::path& work, const fs::path& fixtures) {
    if (!fs::exists(fixtures / "android.hfpatch")) {
        std::printf("SKIP the update: no fixtures at %s\n", fixtures.string().c_str());
        return;
    }
    TestServer server;
    _putenv_s("MH4UHF_TEST_API", server.base().c_str());
    const std::vector<Served> files = {{"HeavenfallBeta-android-USA.hfpatch", "android.hfpatch"},
                                       {"HeavenfallBeta-android-USA-XX.hfpatch", "android_xx.hfpatch"},
                                       {"HeavenfallBeta-android-USA-HUD80.hfpatch", "android_variant.hfpatch"},
                                       {"HeavenfallBeta-3ds-shared.hfpack", "shared.hfpack"}};
    Publish(server, fixtures, "v0.4.0", files);
    const fs::path home = work / "home", saves = work / "game_saves";
    MakeSave(saves, SampleRecord(512,'S'));
    const Places p = places_of(home.string(), (home / "user").string(), saves.string(), (work / "save_backups").string());
    const std::string game = (fixtures / "made_up_game.cxi.bin").string(), upd = (fixtures / "made_up_update.cia.bin").string();
    const std::string code_android = Expected(fixtures, "android"), code_variant = Expected(fixtures, "variant");
    CHECK(code_android.size() == 64 && code_variant.size() == 64);
    const fs::path out_file = work / "mount_out.txt";
    auto run_mount = [&](const std::vector<std::string>& args, const std::string& base) {
        MountArgs m;
        std::string why;
        if (!mount_args(args, &m, &why)) return -2;
        std::FILE* out = _wfopen(out_file.wstring().c_str(), L"wb");
        LineReport report(out, nullptr);
        const int rc = mount(m, p, base, upd, kUsa, false, "1.2.0", report);
        std::fclose(out);
        return rc;
    };
    Installed inst;

    // a first mount: the set, the shared file, the save kept, the mod made, installed.json, the flags
    CHECK(run_mount({"--mount", "--game-folder", "G"}, game) == 0);
    const std::string lines = Slurp(out_file);
    CHECK(lines.find("@@stage check\n") == 0);
    CHECK(lines.find("@@stage set\n") != std::string::npos && lines.find("@@stage shared\n") != std::string::npos);
    CHECK(lines.find("@@stage backup\n") < lines.find("@@stage apply\n") && lines.find("@@stage apply\n") < lines.find("@@stage done\n"));
    CHECK(lines.find("@@progress 100\n") != std::string::npos && lines.find("@@error") == std::string::npos);
    if (lines.find("@@error") != std::string::npos) std::printf("  (%s)\n", lines.c_str());
    CHECK(read_installed(p, &inst) && inst.edition == "heavenfall_beta" && inst.mod_version == "v0.4.0" && !inst.xx);
    CHECK(inst.set_name == "HeavenfallBeta-android-USA.hfpatch" && inst.set_sha256 == Sha(fixtures / "android.hfpatch"));
    CHECK(inst.code_sha256 == code_android && inst.variant.empty() && !inst.has_library && inst.library_id.empty());
    std::string digest;
    CHECK(mod_code_digest(p.mod, &digest) && digest == inst.mod_code_sha256);
    CHECK(Sha(fs::path(p.mod) / "exefs" / "code.bin") == code_android);
    CHECK(!fs::exists(p.staging) && !fs::exists(p.old));
    CHECK(fs::is_empty(p.downloads()));  // (the sets deleted once applied)
    CHECK(!backup_expected(p.backups).empty());
    CHECK(Slurp(SdmcOf(saves) / "extdata" / "00000000" / "00001263" / "user" / "hfoption").size() == 16);
    CHECK(!fs::exists(p.xx_file()));
    const std::string first_json = Slurp(p.installed_file());
    CHECK(first_json.rfind("{\"format\":2,\"edition\":\"heavenfall_beta\",\"mod_version\":\"v0.4.0\",", 0) == 0);

    // up to date: nothing downloaded again
    const int set_requests = server.snapshot("/github/" + REPO + "/releases/download/v0.4.0/HeavenfallBeta-android-USA.hfpatch").requests;
    Request rq;
    rq.places = p, rq.base = game, rq.update = upd, rq.app_version = "1.2.0";
    Captured c;
    Outcome o = update(rq, c, nullptr);
    CHECK(o.result == Result::up_to_date && o.installed && !o.offline && Joined(c.stages) == "check done" && c.last == 1000);
    CHECK(server.snapshot("/github/" + REPO + "/releases/download/v0.4.0/HeavenfallBeta-android-USA.hfpatch").requests == set_requests);
    CHECK(Slurp(p.installed_file()) == first_json);

    // the code library: none, then one with no record (unknown), recorded (good), other tools
    const fs::path dll = work / "gamefolder" / "mh4u_code_native.dll";
    LibraryOnDisk lib{dll.string(), "id-1", "id-1"};
    CHECK(library_now(p, lib) == Library::none);
    Spit(dll, std::string(5000, 'L'));
    CHECK(library_now(p, lib) == Library::unknown);
    std::string why;
    CHECK(record_library(p, lib, &why) && library_now(p, lib) == Library::good);
    CHECK(read_installed(p, &inst) && inst.has_library && inst.library_id == "id-1" && inst.library_code_sha256 == inst.mod_code_sha256 &&
          inst.library_file.size == 5000 && inst.library_file.sha256 == Sha(dll));
    CHECK(library_now(p, LibraryOnDisk{dll.string(), "id-1", "id-2"}) == Library::other_tools);
    Spit(dll, std::string(5001, 'L'));
    CHECK(library_now(p, lib) == Library::unknown);  // (another file than the recorded one)
    Spit(dll, std::string(5000, 'L'));
    CHECK(library_now(p, lib) == Library::good);     // (the same bytes again, whatever its time)
    {  // the mod on the disk is not the one the library was built for, though installed.json still says it is
        const std::string code_file = (fs::path(p.mod) / "exefs" / "code.bin").string();
        const std::string original = Slurp(code_file);
        Spit(code_file, "another code");
        CHECK(library_now(p, lib) == Library::other_mod);
        Spit(code_file, original);
        CHECK(library_now(p, lib) == Library::good);
    }

    // another variant: the mount's variant goes into the options; its set over the default's; the library stale
    c = Captured();
    CHECK(run_mount({"--mount", "--game-folder", "G", "--variant", "HUD80"}, game) == 0);
    CHECK(read_installed(p, &inst) && inst.variant == "HUD80" && inst.code_sha256 == code_variant && inst.library_id == "id-1");
    CHECK(hfopt::variant(hfopt::read(p.options_file())) == "HUD80" && hfopt::read(p.options_file()).single_screen);
    CHECK(library_now(p, lib) == Library::other_mod);
    CHECK(hfopt::installed_variant_now() == "HUD80");  // (heavenfall_options.h reads the same record: use_places)

    // Neither a startup option change nor a forced mount may replace HUD80 with an older or incomplete release.
    {
        const std::string before = Slurp(p.installed_file());
        Publish(server, fixtures, "v0.3.9", files);
        c = Captured();
        o = update(rq, c, nullptr);
        CHECK(o.result == Result::failed && o.installed && Joined(c.stages) == "check failed");
        CHECK(run_mount({"--mount", "--game-folder", "G"}, game) == 1);
        CHECK(Slurp(out_file).find("@@error") != std::string::npos);
        Publish(server, fixtures, "v0.4.0", files);
        CHECK(run_mount({"--mount", "--game-folder", "G", "--variant", "HUD70"}, game) == 1);
        CHECK(Slurp(p.installed_file()) == before && hfopt::installed_variant_now() == "HUD80");
    }

    // back to the default by the options alone (an update at start)
    hfopt::write(p.options_file(), options_for_variant(hfopt::read(p.options_file()), ""));
    rq.variant = "";
    c = Captured();
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::updated && Joined(c.stages) == "check set shared backup apply done");
    CHECK(read_installed(p, &inst) && inst.variant.empty() && inst.code_sha256 == code_android);
    CHECK(library_now(p, lib) == Library::good);  // (the same code as the library was built from)

    // MH XX given: the sets with MH XX; its path kept
    {  // MH4G asked for and this release has no set with it: --mount says so and changes nothing
        const std::string mh4g = (fixtures / "made_up_mh4g.cxi.bin").string();
        CHECK(run_mount({"--mount", "--game-folder", "G", "--mh4g", mh4g}, "") == 1);
        CHECK(run_mount({"--mount", "--game-folder", "G", "--mh4g", mh4g + ".gone"}, "") == 1);
        CHECK(read_installed(p, &inst) && !inst.mh4g && mh4g_path_in(p.dir).empty());
        CHECK(set_mh4g_path_in(p.dir, mh4g) && mh4g_path_in(p.dir) == mh4g && xx_path(p).empty());
        CHECK(set_mh4g_path_in(p.dir, "") && mh4g_path_in(p.dir).empty());
    }
    const std::string xx = (fixtures / "made_up_xx.cxi.bin").string();
    CHECK(run_mount({"--mount", "--game-folder", "G", "--xx", xx}, game) == 0);
    CHECK(read_installed(p, &inst) && inst.xx && inst.set_name == "HeavenfallBeta-android-USA-XX.hfpatch");
    CHECK(xx_path(p) == xx);
    CHECK(run_mount({"--mount", "--game-folder", "G", "--xx", (work / "none.3ds").string()}, game) == 1);
    CHECK(Slurp(out_file).find("@@error MH XX was not found") == 0);
    // (--mount checks everything before it changes anything: no game, and the options and MH XX's path stay as they were)
    {
        const std::string before_options = Slurp(p.options_file());
        CHECK(run_mount({"--mount", "--game-folder", "G", "--variant", "TwoScreens", "--xx", (fixtures / "android.hfpatch").string()}, "") == 1);
        CHECK(Slurp(out_file).find("@@error The game was not found") == 0);
        CHECK(Slurp(p.options_file()) == before_options && xx_path(p) == xx);
    }
    // MH XX moved away after it was given (an update at start): the mod is made without it, with a note, and the start does
    // not fail; the path stays given (it is chosen again, or forgotten, on the settings' page)
    rq.xx = (work / "none.3ds").string(), rq.force_mod = true;
    c = Captured();
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::updated && o.error.empty());
    CHECK(o.note.find("MH XX was not found: ") == 0 && o.note.find("none.3ds") != std::string::npos && o.note.find("without it") != std::string::npos);
    CHECK(read_installed(p, &inst) && !inst.xx && inst.mod_version == "v0.4.0" && inst.set_name == "HeavenfallBeta-android-USA.hfpatch" && fs::exists(p.mod));
    rq.force_mod = false;
    rq.es = true;
    c = Captured();
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::up_to_date && o.note.find("No se encontró MH XX: ") == 0);
    rq.es = false;

    // a newer release: made again, the save's copy replaced
    Publish(server, fixtures, "v0.4.1", files);
    rq.xx = xx;
    c = Captured();
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::updated && read_installed(p, &inst) && inst.mod_version == "v0.4.1" && inst.xx);
    {
        int copies = 0;
        for (const auto& e : fs::directory_iterator(p.backups))
            if (e.is_directory()) copies++;
        CHECK(copies == 1 && Slurp(fs::path(p.backups) / "latest.txt").find("_mod-v0.4.0_app-1.2.0") != std::string::npos);
    }

    // MH XX gone while the mod made with it needs no change: it stays as it is (an unplugged disk takes nothing out of it)
    rq.xx = (work / "none.3ds").string();
    c = Captured();
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::up_to_date && o.note.find("stays as it is") != std::string::npos && read_installed(p, &inst) && inst.xx);
    rq.xx = xx;

    // the mod changed by hand: made again; a swap cut short: put right first
    Spit(fs::path(p.mod) / "exefs" / "code.bin", "edited");
    c = Captured();
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::updated && Sha(fs::path(p.mod) / "exefs" / "code.bin") == code_android);
    fs::rename(p.mod, p.old);
    Spit(fs::path(p.staging) / "half", "x");
    c = Captured();
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::up_to_date && fs::exists(fs::path(p.mod) / "exefs" / "code.bin") && !fs::exists(p.old) &&
          !fs::exists(p.staging));

    // a game the set was not made for (the European game under the American sets): refused by the applier, the installed mod
    // untouched, the error in the player's language
    std::string kept = Slurp(p.installed_file());
    CHECK(run_mount({"--mount", "--game-folder", "G", "--xx", xx}, (fixtures / "made_up_game_eur.cxi.bin").string()) == 1);
    CHECK(Slurp(out_file).find("@@error This copy of the game is not of the region this mod was made for\n") != std::string::npos);
    CHECK(Slurp(p.installed_file()) == kept && Sha(fs::path(p.mod) / "exefs" / "code.bin") == code_android && !fs::exists(p.staging));
    {
        MountArgs m;
        std::string w;
        mount_args({"--mount", "--game-folder", "G"}, &m, &w);
        std::FILE* out = _wfopen(out_file.wstring().c_str(), L"wb");
        LineReport report(out, nullptr);
        CHECK(mount(m, p, (fixtures / "made_up_game_eur.cxi.bin").string(), upd, kUsa, true, "1.2.0", report) == 1);
        std::fclose(out);
        CHECK(Slurp(out_file).find("@@error Esta copia del juego no es de la región para la que se hizo este mod\n") != std::string::npos);
    }

    // a release with no sets with MH XX, and --mount asked for MH XX: it says so and changes nothing
    {
        const std::vector<Served> plain = {{"HeavenfallBeta-android-USA.hfpatch", "android.hfpatch"}, {"HeavenfallBeta-3ds-shared.hfpack", "shared.hfpack"}};
        Publish(server, fixtures, "v0.4.8", plain);
        const std::string before_json = Slurp(p.installed_file());
        CHECK(run_mount({"--mount", "--game-folder", "G", "--xx", xx}, game) == 1);
        CHECK(Slurp(out_file).find("@@error This release of Heavenfall has no version with MH XX\n") != std::string::npos);
        CHECK(Slurp(p.installed_file()) == before_json && xx_path(p) == xx);
        // a release whose set a newer program is needed for: --mount of an old program says what to do
        const std::vector<Served> newer = {{"HeavenfallBeta-android-USA.hfpatch", "set_newer.hfpatch"}, {"HeavenfallBeta-3ds-shared.hfpack", "shared.hfpack"}};
        Publish(server, fixtures, "v0.4.9", newer);
        CHECK(run_mount({"--mount", "--game-folder", "G"}, game) == 1);
        const std::string said = Slurp(out_file);
        CHECK(said.find("@@error This mod needs a newer version of the program: open MH4UHeavenfallPC.exe once") != std::string::npos);
        CHECK(Slurp(p.installed_file()) == before_json);
        MountArgs m;
        std::string w;
        mount_args({"--mount", "--game-folder", "G"}, &m, &w);
        std::FILE* out = _wfopen(out_file.wstring().c_str(), L"wb");
        LineReport report(out, nullptr);
        CHECK(mount(m, p, game, upd, kUsa, true, "1.2.0", report) == 1);
        std::fclose(out);
        CHECK(Slurp(out_file).find("@@error Este mod necesita una versión más nueva del programa: abre MH4UHeavenfallPC.exe una vez") != std::string::npos);
        // the program is running (the window, another mode): --mount waits briefly and then exits 3, changing nothing
        Publish(server, fixtures, "v0.4.9", files);
        RunLock running;
        CHECK(running.take(p.dir, 0));
        out = _wfopen(out_file.wstring().c_str(), L"wb");
        LineReport busy(out, nullptr);
        const auto t0 = std::chrono::steady_clock::now();
        CHECK(mount(m, p, game, upd, kUsa, false, "1.2.0", busy, 200) == kExitRunning);
        std::fclose(out);
        CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(5));
        CHECK(Slurp(out_file).find("@@error MH4U Heavenfall PC is open") == 0);
        CHECK(Slurp(p.installed_file()) == before_json && !fs::exists(p.staging) && xx_path(p) == xx);
        running.release();
        CHECK(run_mount({"--mount", "--game-folder", "G", "--xx", xx}, game) == 0);  // (free again: it goes through)
        CHECK(read_installed(p, &inst) && inst.mod_version == "v0.4.9");
        kept = Slurp(p.installed_file());
    }

    // offline: what is installed plays (another variant too: with no release its set is not known, as UpdatePlan's
    // Variants.effective), and a mod that has to be made again fails with the connection's words, its record kept
    _putenv_s("MH4UHF_TEST_API", "http://127.0.0.1:1");
    c = Captured();
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::up_to_date && o.offline && o.installed);
    rq.variant = "HUD80";
    c = Captured();
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::up_to_date && o.offline && Slurp(p.installed_file()) == kept);
    rq.variant = "";
    Spit(fs::path(p.mod) / "exefs" / "code.bin", "edited");
    c = Captured();
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::failed && o.offline && o.installed && o.error == "The connection failed or was cut");
    if (o.error != "The connection failed or was cut")
        std::printf("  (%s / %s / %s)\n", result_name(o.result), o.error.c_str(), o.detail.c_str());
    CHECK(Slurp(p.installed_file()) == kept && Joined(c.stages) == "check failed");

    // a cancel before anything is fetched
    _putenv_s("MH4UHF_TEST_API", server.base().c_str());
    std::atomic<bool> stop{true};
    c = Captured();
    o = update(rq, c, &stop);
    CHECK(o.result == Result::cancelled && Slurp(p.installed_file()) == kept);
    _putenv_s("MH4UHF_TEST_API", "");
}

// ---- the game folder's game changes region: the update over the same fixtures. The European sets are the American fixture
// sets served under the European names (the update chooses the sets by the region it is given; the applier's own refusal of
// a set of another region is its own tests', and the American refusal is the case above)
// Synthetic, checksummed MH4U records. A short dummy hunter must fail the snapshot preflight.
static std::string SampleRecord(unsigned size, char tag) {
    static const saves::Cipher cipher;
    std::vector<uint32_t> words(size / 4);
    words[0] = 16;
    words[1] = words[2] = tag;
    if (size == 494592) { words.back() = tag; words[1] += tag; }
    uint32_t seed = 1;
    for (unsigned i = 2; i < size / 2; ++i) {
        seed = seed * 176 % 0xff53;
        words[i / 2] ^= seed << (i % 2 * 16);
    }
    for (unsigned i = size == 494592 ? 6 : 0; i < words.size(); i += 2) cipher.block(words[i], words[i+1], 0, 1);
    return {reinterpret_cast<const char*>(words.data()), size};
}
static void CheckedRegion(const fs::path& root, const std::string& region, const std::string& tag, int hunters) {
    RegionSave(root, region, tag, hunters);
    Spit(ExtOf(root, region) / "user" / "cardbox", SampleRecord(270336, tag.front()));
    Spit(DataOf(root, region) / "system", SampleRecord(512, tag.front()));
    for (int u = 1; u <= hunters; ++u)
        Spit(DataOf(root, region) / ("user" + std::to_string(u)), SampleRecord(81408, tag.front()));
}

// The answer "Play as it is" ends with the next good copy of that file, and the program's own hf_seed folder, left by a
// game closed before it made its extdata, does not stop a region move (any other unknown file there does).
static void save_answers_end(const fs::path& work) try {
    auto root = work/"again", slot = DataOf(root,kEur)/"user1";
    saves::Store store(root,work/"again_backups",work);
    CheckedRegion(root,kEur,"A",1);
    store.Seed();
    Spit(slot,"");
    store.Answer(store.Offer(false).id,false);
    CHECK(store.Offer(false).id.empty());
    Spit(slot,SampleRecord(81408,'B'));
    store.Seed();
    CHECK(store.List().size()==2);
    Spit(slot,"");
    CHECK(!store.Offer(false).id.empty());
    Spit(slot,SampleRecord(81408,'B'));
    Spit(ExtOf(root,kEur)/"hf_seed"/"hfoption","own");
    store.Begin("region");
    CHECK(store.Status(false)=="Verified hunters: 1 (EUR). This matches the earlier copy.");
    store.Clear();
    Spit(ExtOf(root,kEur)/"mine"/"notes","keep");
    bool refused = false;
    try { store.Begin("region"); } catch (const std::exception&) { refused = true; }
    CHECK(refused && !fs::exists(store.Note()));
} catch (const std::exception& e) { std::printf("save answers: %s\n",e.what()); CHECK(false); }

static void save_choices(const fs::path& work) try {
    auto root = work/"local", data = DataOf(root,kEur), slot = data/"user1", sys = data/"system";
    auto ext = ExtOf(root,kEur)/"user", box = ext/"cardbox", card = ext/"card1";
    saves::Store store(root,work/"backups",work);
    auto a = SampleRecord(81408,'A'), b = SampleRecord(81408,'B'), c = SampleRecord(81408,'C');
    auto aa = SampleRecord(494592,'A'), bb = SampleRecord(494592,'B');
    auto rejects = [](auto action) {
        try { action(); } catch (const std::exception&) { return true; }
        return false;
    };
    Spit(slot,"torn");
    CHECK(store.Offer(false).id.empty()); // No backup, never ask.
    CheckedRegion(root,kEur,"A",1);
    Spit(card,aa);
    auto seed = [&]{
        auto start = std::chrono::steady_clock::now();
        store.Seed();
        return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    };
    double first = seed(), same = seed();
    std::printf("Startup backup, 846854 bytes: first %.2f ms, unchanged %.2f ms\n",first,same);
    auto baseline = store.Latest();
    CHECK(store.List().size()==1 && Slurp(DataOf(baseline,kEur)/"user1")==a);
    CheckedRegion(root,kUsa,"B",1);
    fs::remove(slot);
    CHECK(store.Offer(false).id.empty());
    Spit(slot,a+std::string(512,0));
    CHECK(store.Offer(false).id.empty()); // Padded user1 and an unused zero-length user3.
    Spit(slot,"");
    auto q = store.Offer(false);
    CHECK(!q.id.empty() && q.message.starts_with("Hunter slot 1 (EUR)") && q.keep=="Play as it is");
    CHECK(store.Offer(true).keep=="Jugar tal cual");
    store.Answer(q.id,false);
    CHECK(!fs::file_size(slot) && Slurp(DataOf(root,kUsa)/"user1")==b);
    CHECK(store.Offer(false).id.empty()); // "Play as it is" holds while the file stays the same.
    Spit(slot,"short");
    CHECK(!store.Offer(false).id.empty());
    Spit(slot,a); Spit(sys,"x");
    CHECK(store.Offer(false).message.starts_with("System data"));
    Spit(sys,SampleRecord(512,'A'));
    auto bad = a; bad.back() ^= 1; Spit(slot,bad);
    CHECK(store.Offer(false).id==q.id);
    // Hold user1 through a restore. A new process must ask, and reuse its one original preimage.
    HANDLE held = CreateFileW(slot.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    CHECK(held!=INVALID_HANDLE_VALUE && rejects([&]{ store.Answer(q.id,true); }));
    CloseHandle(held);
    auto after = store.Offer(false);
    CHECK(after.id==q.id && after.restore=="Restore that copy" && after.message.starts_with("Restoring"));
    fs::path aside;
    for (auto& f : fs::directory_iterator(root))
        if (f.path().filename().string().starts_with("save-damaged-"+store.Pending().stamp)) aside = f.path();
    CHECK(Slurp(DataOf(aside,kEur)/"user1")==bad && Slurp(DataOf(aside,kUsa)/"user1")==b);
    store.Answer(after.id,true);
    CHECK(Slurp(slot)==a && !fs::exists(DataOf(root,kUsa)/"user1") && !fs::exists(store.Note()));
    CHECK(store.Status(false).starts_with("Verified hunters: 1 (EUR)."));
    // Choosing "Play as it is" after a cut restore clears its note.
    store.Record("restore",store.Latest());
    store.Answer(store.Offer(false).id,false);
    CHECK(!fs::exists(store.Note()));
    int asides = 0;
    for (auto& f : fs::directory_iterator(root)) asides += f.path().filename().string().starts_with("save-damaged-");
    CHECK(asides==1);
    for (auto kind : {"import","undo","folder","quests","region","migration"}) {
        store.Begin(kind);
        Spit(slot,b);
        auto pending = store.Offer(false);
        CHECK(Slurp(slot)==b && pending.restore=="Go back to the save from before");
        store.Answer(pending.id,true);
        CHECK(Slurp(slot)==a && !fs::exists(store.Note()));
        store.Begin(kind);
        Spit(slot,c);
        store.Answer(store.Offer(false).id,false);
        CHECK(Slurp(slot)==c && !fs::exists(store.Note()));
        Spit(slot,a);
    }
    CHECK(!saves::Store(work/"other",work/"backups",work).Again());
    CHECK(store.Again() && !store.Again()); // One update stops after a region note is answered.
    store.Begin("import"); Spit(slot,b);
    held = CreateFileW(store.Note().c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    CHECK(held!=INVALID_HANDLE_VALUE && rejects([&]{ store.Answer(store.Offer(false).id,false); }));
    CloseHandle(held);
    Spit(slot,c); store.Done();
    CHECK(store.Offer(false).id.empty() && Slurp(slot)==c);
    auto orphan = store.Group()/("."+saves::Stamp());
    Spit(orphan/".partial",store.Seal(orphan,"pending"));
    Spit(DataOf(orphan,kEur)/"system","cut");
    store.Prune();
    CHECK(!fs::exists(orphan));
    // A card torn 64 KiB into a full-size write, then a damaged cardbox. Neither can retire A.
    Spit(card,bb.substr(0,65536)+aa.substr(65536));
    auto take = [&]{store.Take([]{return true;});};
    take(); // A damaged file doesn't stop copies of the rest, and it is offered back.
    CHECK(!store.Sound() && store.Offer(false).message.starts_with("Guild Card data (EUR) is damaged."));
    Spit(card,aa); auto brokenBox = Slurp(box); brokenBox.back() ^= 2; Spit(box,brokenBox);
    take();
    Spit(box,SampleRecord(270336,'A'));
    CHECK(store.Sound());
    auto reader = saves::Reader(card);
    CHECK(reader!=INVALID_HANDLE_VALUE && DeleteFileW(card.c_str()));
    CloseHandle(reader);
    for (char tag : std::string("DEF")) { Spit(sys,SampleRecord(512,tag)); take(); }
    CHECK(store.Valid(baseline)); // Newer saves lack card1.
    Spit(baseline/"personal","keep");
    Spit(card,bb);
    take();
    CHECK(!fs::exists(baseline/".complete") && Slurp(baseline/"personal")=="keep");
    auto other = data.parent_path()/"00000002/extra";
    Spit(other,"unrelated"); Spit(ext/"personal","keep");
    auto source = work/"import";
    Spit(DataOf(source,kEur)/"user1",b); Spit(DataOf(source,kEur)/"system",SampleRecord(512,'B'));
    store.Begin("import"); store.Restore(source); store.Done();
    CHECK(Slurp(slot)==b && fs::exists(card) && Slurp(other)=="unrelated" && Slurp(ext/"personal")=="keep");
    // A USA save imported on its own lands in the USA folders and leaves EUR alone.
    auto usa = work/"import-usa";
    CheckedRegion(usa,kUsa,"C",1);
    store.Begin("import"); store.Restore(usa); store.Done();
    CHECK(Slurp(DataOf(root,kUsa)/"user1")==c && Slurp(slot)==b);
    // A damaged live save is kept aside as it is and does not block bringing in a good one.
    Spit(slot,bad);
    store.Begin("import");
    store.Restore(source); store.Done();
    CHECK(Slurp(slot)==b);
    bool keptAside = false;
    for (auto& f : fs::directory_iterator(root))
        keptAside |= f.path().filename().string().starts_with("save-damaged-") && Slurp(DataOf(f.path(),kEur)/"user1")==bad;
    CHECK(keptAside);
    // What Android exports: a copy of the save as it is now, the same one while nothing changes.
    auto exported = store.Take([]{return true;});
    CHECK(store.Take([]{return true;})==exported);
    Spit(slot,c);
    auto newer = store.Take([]{return true;});
    CHECK(newer!=exported && Slurp(DataOf(newer,kEur)/"user1")==c);
    Spit(slot,b);
    CHECK(rejects([&]{store.Begin("region");}) && !fs::exists(store.Note()));
    Spit(ext/"hfmodreq","request");
    fs::remove(ext/"personal");
    store.Begin("region"); store.Done();
    // A snapshot can be read repeatedly while the live file is open and truncated. No extra copies.
    seed();
    auto count = store.List().size();
    std::ofstream writer(slot,std::ios::binary);
    for (int i=0; i<7; ++i) CHECK(Slurp(DataOf(store.Latest(),kEur)/"user1")==b);
    CHECK(store.List().size()==count && fs::file_size(slot)==0);
} catch (const std::exception& e) {
    std::printf("Unexpected save exception: %s\n",e.what());
    CHECK(false);
}

static size_t Asides(const fs::path& root) {
    size_t n = 0;
    for (auto& f : fs::directory_iterator(root)) n += f.path().filename().string().starts_with("save-damaged-");
    return n;
}
// Empty but sealed banks, with independently computed zlib CRCs.
static void PutWord(std::string& b, size_t at, uint32_t v) {
    for (int i=0; i<4; ++i) b[at+i] = char(v>>(8*i));
}
static std::string Bank(bool user, int version) {
    std::string b(user ? (version==3 ? 0x9000 : 0x6000) : 0x5000,0);
    b.replace(0,4,user ? "HFXU" : "HFXC");
    b[4]=char(version); b[6]=1; b[7]=char(user && version>=2 ? 128 : 0); b[8]=1;
    PutWord(b,60,user ? (version==3 ? 0x445c35e3 : version==2 ? 0x11a4c347 : 0x935c74f0)
                      : (version==4 ? 0x1377f866 : 0xb7f5dae6));
    return b;
}
static std::string Heav() {
    std::string b(0xa000,0);
    b.replace(0,4,"HFHV"); b[4]=b[6]=1;
    PutWord(b,12,0xf894785e);
    b[16]=b[18]=1; b[20]=12; b[48]=b[52]=b[56]=1;
    PutWord(b,44,0x6c639039);
    return b;
}
static void extra_copies(const fs::path& work) try {
    // Both the live file and the nested temporary and final copies exceed MAX_PATH.
    auto deep = work/std::string(100,'a')/std::string(100,'b');
    saves::Store store(deep/"live",deep/"backups",deep);
    auto data = DataOf(store.root,kEur), ext = ExtOf(store.root,kEur)/"user";
    CHECK((data/"system").native().size()>MAX_PATH);
    saves::disk::create_directories(data);
    saves::disk::create_directories(ext);
    saves::Write(data/"system",SampleRecord(512,'A'));
    saves::Write(data/"user1",SampleRecord(81408,'A'));
    const auto old = Bank(true,2), user = Bank(true,3), card = Bank(false,4);
    std::vector<std::pair<std::string,std::string>> files = {
        {"hfxu1a",user},{"hfxu1b",old},{"hfxc1a",card},{"hfxc1b",Bank(false,3)},
        {"hfkeep1",user+card},{"hfkeep102",user+card},{"hfheav1",Heav()},{"hfold1",SampleRecord(81408,'A')}};
    std::string sets(0x2000,0), pool(0x1e000,0), dex(0x800,0);
    for (auto b : {&sets,&pool,&dex}) {
        (*b)[4]=(*b)[24]=1;
        (*b)[6]=64;
    }
    sets.replace(0,4,"HFLS"); PutWord(sets,12,0x23bfaa39);
    sets[26]=sets[27]=40; sets[28]=64; sets[30]=32; sets[36]=64; sets[38]=64; sets[39]=10;
    pool.replace(0,4,"HFGQ"); PutWord(pool,12,0xb68e0cc4);
    PutWord(pool,26,400); PutWord(pool,28,0x130); pool[30]=64; pool[36]=50;
    dex.replace(0,4,"HFDX"); PutWord(dex,12,0x96f36275);
    PutWord(dex,26,256); dex[28]=2; dex[30]=64;
    files.emplace_back("hfset1a",sets);
    files.emplace_back("hfgqp1b",pool);
    files.emplace_back("hfdex1b",dex);
    for (auto& [name,b] : files) saves::Write(ext/name,b);
    saves::Write(ext/"hfkeep100",user+card);
    CHECK(store.Sound() && store.Seed());
    std::string error;
    auto update = [&] { return backup_make((deep/"update").string(),store.root.string(),"v1","1.4.0",1700000000000LL,&error); };
    auto before = update();
    CHECK(!before.empty() && error.empty());
    auto checked = saves::PathOf(before)/"00126100/extdata/user/hfxu1a";
    CHECK(saves::Read(checked)==user);
    saves::Write(ext/"hfkeep100",user);
    auto during = update();
    CHECK(store.Sound() && !during.empty() && error.empty());
    CHECK(saves::Read(checked.parent_path()/"hfkeep100")==user+card);
    checked = saves::PathOf(during)/"00126100/extdata/user/hfxu1a";
    auto first = store.Latest();
    CHECK(!first.empty() && store.Valid(first) && saves::Read(ExtOf(first,kEur)/"user/hfxu1a")==user);
    for (auto& [name,b] : files) {
        auto torn = b;
        torn[name=="hfheav1" ? 56 : b.size()-1] ^= 1;
        saves::Write(ext/name,torn);
        CHECK(!store.Sound() && store.Damaged().filename()==name);
        saves::Write(ext/name,b.substr(0,17));
        auto q = store.Offer(false);
        CHECK(q.id==first.filename() && q.message.starts_with("Heavenfall file "+name));
        CHECK(store.Offer(true).message.starts_with("El archivo de Heavenfall "+name));
        saves::Write(ext/name,b);
    }
    // A newer copy with a good user bank but a torn card is a worse whole-save restore.
    saves::Write(ext/"hfxc1a",card.substr(0,17));
    CHECK(!update().empty() && error.empty() && saves::Read(checked)==user);
    CHECK(store.Seed());
    saves::Write(ext/"hfxc1a",card);
    for (int i=0; i<4; ++i) {
        saves::Write(ext/"hfxu1a",user.substr(0,17+i));
        CHECK(store.Seed());
    }
    CHECK(store.Valid(first) && store.Offer(false).id==first.filename());
    store.Answer(store.Offer(false).id,true);
    CHECK(store.Sound() && saves::Read(ext/"hfxu1a")==user && saves::Read(ext/"hfxc1a")==card);
    for (auto& b : {Bank(true,1)+card,old+card,old+std::string(0x3000,0)+card,
                    std::string(0x9000,0)+card,user+std::string(0x5000,0)}) {
        saves::Write(ext/"hfkeep1",b);
        CHECK(store.Sound());
    }
    saves::Write(ext/"hfkeep1",user+card.substr(0,17));
    CHECK(!store.Sound());
    saves::Write(ext/"hfkeep1",user+card);
    saves::Write(ext/"hfxu1a",user.substr(0,0x6000)); // v3 cut to the old length
    CHECK(!store.Sound());
    saves::Write(ext/"hfxu1a",old+std::string(0x3000,0));
    CHECK(store.Sound());
} catch (const std::exception& e) { std::printf("Extra copies: %s\n",e.what()); CHECK(false); }

static void numbered_copies(const fs::path& work) try {
    saves::Store store(work/"live",work/"backups",work);
    auto ext = ExtOf(store.root,kEur)/"user";
    auto slot1 = Bank(true,3)+Bank(false,4);
    auto card = Bank(false,4);
    card[6]=2; PutWord(card,60,0x37f7060c);
    auto slot2 = std::string(0x9000,0)+card;
    card[6]=3; PutWord(card,60,0x2b88ac2a);
    auto slot3 = std::string(0x9000,0)+card;
    Spit(ext/"hfkeep100",slot1);
    Spit(ext/"hfkeep102",slot1);
    Spit(ext/"hfkeep201",slot2);
    Spit(ext/"hfkeep363",slot3);
    CHECK(store.Sound() && store.Seed());
    auto first = store.Latest();
    CHECK(saves::Inventory(first).size()==4);
    store.Begin("region"); store.Done();
    // A replacement in progress is copied verbatim but never triggers a damage prompt.
    Spit(ext/"hfkeep100","partial");
    CHECK(store.Sound() && store.Offer(false).id.empty() && store.Seed());
    auto copy = store.Latest();
    CHECK(saves::Read(ExtOf(copy,kEur)/"user/hfkeep100")=="partial");
    CHECK(saves::Read(ExtOf(copy,kEur)/"user/hfkeep201")==slot2);
    Spit(ext/"hfkeep100",std::string(0xe000,0));
    CHECK(store.Sound() && store.Offer(true).id.empty());
    Spit(ext/"hfkeep100","partial");
    Spit(ext/"hfkeep102",slot2);
    CHECK(!store.Sound() && store.Damaged().filename()=="hfkeep102");
    for (int i=0; i<4; ++i) {
        Spit(ext/"hfkeep102",slot1.substr(0,20+i));
        CHECK(store.Seed());
    }
    CHECK(store.Valid(first) && store.Offer(false).id==copy.filename());
    Spit(ext/"hfkeep163",slot1);
    store.Answer(store.Offer(false).id,true);
    CHECK(store.Sound() && Slurp(ext/"hfkeep102")==slot1 && Slurp(ext/"hfkeep163")==slot1);
    // Import and undo replace matching archives without losing ones missing from either side.
    auto source = work/"source";
    Spit(ExtOf(source,kEur)/"user/hfkeep100",slot1);
    Spit(ExtOf(source,kEur)/"user/hfkeep101",slot1);
    Spit(ext/"quest1","event");
    store.Begin("import");
    auto undo = store.Latest();
    store.Restore(source); store.Done();
    CHECK(Slurp(ext/"hfkeep100")==slot1 && Slurp(ext/"hfkeep363")==slot3 && Slurp(ext/"quest1")=="event");
    store.Begin("undo"); store.Restore(undo); store.Done();
    CHECK(Slurp(ext/"hfkeep100")=="partial" && Slurp(ext/"hfkeep101")==slot1);
    auto known = saves::Inventory(store.root,true);
    for (auto name : {"hfkeep010","hfkeep164","hfkeep199","hfkeep3010","hfkeep10","hfkeep20x"})
        Spit(ext/name,"unknown");
    CHECK(saves::Inventory(store.root)==known);
    bool refused = false;
    try { saves::Inventory(store.root,true); } catch (...) { refused=true; }
    CHECK(refused);
} catch (const std::exception& e) { std::printf("Numbered copies: %s\n",e.what()); CHECK(false); }

static void import_and_restore(const fs::path& work) try {
    auto root = work/"live", ext = ExtOf(root,kEur)/"user", data = DataOf(root,kEur);
    saves::Store store(root,work/"backups",work);
    CheckedRegion(root,kEur,"A",1);
    Spit(ext/"card1",SampleRecord(494592,'A'));
    Spit(ext/"hfxu1a",Bank(true,3)); Spit(ext/"hfxc1b",Bank(false,4)); Spit(ext/"hfheav1",Heav());
    Spit(ext/"hfkeep1",Bank(true,2)+Bank(false,3)); Spit(ext/"quest1","event"); Spit(ext/"hfoption","options");
    Spit(ext/"hfkeep102",Bank(true,3)+Bank(false,4));
    Spit(ExtOf(root,kUsa)/"user/hfxu1a",Bank(true,3));
    Spit(data.parent_path()/"00000001.metadata","meta");
    // The title's hunter files leave play together. Shared data and the other title stay.
    auto only = work/"only";
    Spit(DataOf(only,kEur)/"system",SampleRecord(512,'B'));
    Spit(DataOf(only,kEur)/"user1",SampleRecord(81408,'B'));
    store.Begin("import"); store.Restore(only); store.Done();
    CHECK(Slurp(data/"user1")==SampleRecord(81408,'B'));
    CHECK(Slurp(ext/"card1")==SampleRecord(494592,'A') && Slurp(ext/"quest1")=="event" && Slurp(ext/"hfoption")=="options");
    CHECK(!fs::exists(ext/"hfxu1a") && !fs::exists(ext/"hfxc1b") && !fs::exists(ext/"hfheav1") && !fs::exists(ext/"hfkeep1"));
    CHECK(Slurp(ext/"hfkeep102")==Bank(true,3)+Bank(false,4));
    CHECK(Slurp(ExtOf(root,kUsa)/"user/hfxu1a")==Bank(true,3));
    CHECK(Asides(root)==1);
    for (auto& f : fs::directory_iterator(root)) if (f.path().filename().string().starts_with("save-damaged-")) {
        auto old = ExtOf(f.path(),kEur)/"user";
        CHECK(saves::Read(DataOf(f.path(),kEur)/"user1")==SampleRecord(81408,'A'));
        CHECK(saves::Read(old/"hfxu1a")==Bank(true,3) && saves::Read(old/"hfxc1b")==Bank(false,4));
        CHECK(saves::Read(old/"hfheav1")==Heav() && saves::Read(old/"hfkeep1")==Bank(true,2)+Bank(false,3));
    }
    // Even identical user bytes cannot establish which revision belongs to a save-only backup.
    Spit(ext/"hfxu1b",Bank(true,1));
    store.Restore(only);
    CHECK(!fs::exists(ext/"hfxu1b") && Asides(root)==2);
    CHECK(Slurp(data.parent_path()/"00000001.metadata")=="meta");
    // Moving to a folder without extdata takes this one's along; a source without any adds none.
    Spit(ext/"hfxu1a",Bank(true,3));
    saves::Store moved(work/"moved",work/"backups",work), bare(work/"bare",work/"backups",work);
    CheckedRegion(moved.root,kEur,"C",1);
    fs::remove(ExtOf(moved.root,kEur)/"user"/"cardbox");
    moved.Restore(root);
    CHECK(Slurp(DataOf(moved.root,kEur)/"user1")==SampleRecord(81408,'B') && Slurp(ExtOf(moved.root,kEur)/"user"/"hfxu1a")==Bank(true,3));
    bare.Restore(only);
    CHECK(!fs::exists(ExtOf(bare.root,kEur)/"user"/"card1") && Slurp(ext/"quest1")=="event");
    // A restore that fails, is retried as it was, then again after more play.
    Spit(ext/"card1",SampleRecord(494592,'A'));
    store.Begin("import");
    Spit(data/"user1",SampleRecord(81408,'C'));
    auto id = store.Offer(false).id;
    HANDLE held = CreateFileW((ext/"card1").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    CHECK(held!=INVALID_HANDLE_VALUE);
    auto fails = [&]{ try { store.Answer(id,true); } catch (const std::exception&) { return true; } return false; };
    CHECK(fails());
    auto kept = Asides(root);
    CHECK(fails() && Asides(root)==kept);
    CloseHandle(held);
    Spit(data/"user1",SampleRecord(81408,'D'));
    store.Answer(id,true);
    CHECK(Asides(root)==kept+1);
    bool found = false;
    for (auto& f : fs::directory_iterator(root))
        found |= f.path().filename().string().starts_with("save-damaged-") && Slurp(DataOf(f.path(),kEur)/"user1")==SampleRecord(81408,'D');
    CHECK(found);
    // A save completed in one folder says nothing about another folder's unfinished operation.
    moved.Begin("folder");
    store.Done();
    CHECK(fs::exists(moved.Note()));
    moved.Done();
    CHECK(!fs::exists(moved.Note()));
    // Closing a question answers nothing.
    CHECK(hfhome::dialog_choice(2,2,false)==-1 && hfhome::dialog_choice(101,2,false)==1 && hfhome::dialog_choice(2,3,true)==2);
} catch (const std::exception& e) {
    std::printf("Unexpected save exception: %s\n",e.what());
    CHECK(false);
}
static void copy_that_fails(const fs::path& work) {
    using namespace std::chrono_literals;
    saves::Store store(work/"live",work/"backups",work);
    CheckedRegion(store.root,kEur,"A",1);
    Spit(store.Group(),"in the way");  // the copies' folder can't be made
    CHECK(!store.Seed());
    mh4n::save_activity::writes = 1;
    auto worker = std::make_shared<saves::Worker>();
    std::thread run([&]{ worker->Run(store); });
    std::this_thread::sleep_for(3500ms);
    int notices = 0;
    auto notice = [&](std::string en, std::string es, int) { if (!en.empty() && !es.empty()) ++notices; };
    worker->Notify(notice);
    worker->Notify(notice);
    CHECK(notices==1);
    fs::remove(store.Group());
    std::this_thread::sleep_for(3500ms);
    CHECK(store.List().empty());  // no retry while the save stays as it is
    ++mh4n::save_activity::writes;
    std::this_thread::sleep_for(3500ms);
    CHECK(store.List().size()==1);
    worker->Request(true);
    run.join();
}

static void region_change(const fs::path& work, const fs::path& fixtures) {
    if (!fs::exists(fixtures / "android.hfpatch")) {
        std::printf("SKIP the change of region: no fixtures at %s\n", fixtures.string().c_str());
        return;
    }
    TestServer server;
    _putenv_s("MH4UHF_TEST_API", server.base().c_str());
    const std::vector<Served> both = {{"HeavenfallBeta-android-USA.hfpatch", "android.hfpatch"},
                                      {"HeavenfallBeta-android-EUR.hfpatch", "android.hfpatch"},
                                      {"HeavenfallBeta-3ds-shared.hfpack", "shared.hfpack"}};
    Publish(server, fixtures, "v0.5.0", both);
    const fs::path home = work / "rc_home", saves = work / "rc_saves";
    const Places p = places_of(home.string(), (home / "user").string(), saves.string(), (work / "rc_save_backups").string());
    CHECK(fs::path(p.region_backups).filename() == "region" && fs::path(p.backups).filename() == "update");
    const std::string game = (fixtures / "made_up_game.cxi.bin").string(), upd = (fixtures / "made_up_update.cia.bin").string();
    CheckedRegion(saves, kUsa, "A", 2);
    Request rq;
    rq.places = p, rq.base = game, rq.update = upd, rq.app_version = "1.2.0", rq.region = kUsa;
    Installed inst;

    // the American game: its sets, the record says so
    Captured c;
    Outcome o = update(rq, c, nullptr);
    CHECK(o.result == Result::updated && o.installed && !o.wrong_region && o.installed_region == kUsa);
    CHECK(read_installed(p, &inst) && inst.region == kUsa && inst.set_name == "HeavenfallBeta-android-USA.hfpatch");
    const fs::path dll = work / "rc_gamefolder" / "mh4u_code_native.dll";
    Spit(dll, std::string(4000, 'L'));
    const LibraryOnDisk lib{dll.string(), "id-1", "id-1"};
    std::string why;
    CHECK(record_library(p, lib, &why) && library_now(p, lib) == Library::good);
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::up_to_date && take_region_notice(p, false).empty());

    // the game folder now has the European game: the mod made again from the European sets, the library's record dropped
    // (built again), the save moved there (its copy first), the notice kept for the window
    rq.region = kEur;
    c = Captured();
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::updated && !o.wrong_region && o.installed_region == kEur && Joined(c.stages) == "check set shared backup apply done");
    CHECK(read_installed(p, &inst) && inst.region == kEur && inst.set_name == "HeavenfallBeta-android-EUR.hfpatch" && !inst.has_library);
    CHECK(library_now(p, lib) == Library::unknown);
    CHECK(Slurp(DataOf(saves, kEur) / "user1") == SampleRecord(81408, 'A') && !fs::exists(DataOf(saves, kUsa)));
    CHECK(Slurp(ExtOf(saves, kEur) / "user" / "cardbox") == SampleRecord(270336, 'A') && fs::exists(ExtOf(saves, kEur) / "user" / "hfoption") == false);
    CHECK(Count(fs::path(p.region_backups)) == 1);
    CHECK(Slurp(p.region_notice_file()) == "moved eur\n");
    CHECK(installed_region_in(p.dir) == kEur && installed_region_in((work / "rc_nothing").string()).empty());
    CHECK(take_region_notice(p, false) == "Your save moved to the European game (a copy is in save_backups/region).");
    CHECK(take_region_notice(p, false).empty() && !fs::exists(p.region_notice_file()));  // (once)
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::up_to_date && !fs::exists(p.region_notice_file()));

    // a note about an earlier move, answered: this update stops and records nothing; the next one moves the save
    {
        saves::Store note(saves::PathOf(p.save_root),saves::PathOf(p.backups).parent_path(),saves::PathOf(p.home));
        note.Begin("region");
        note.Answer(note.Offer(false).id,false);
        rq.region = kUsa;
        o = update(rq, c, nullptr);
        CHECK(o.result == Result::failed && read_installed(p, &inst) && inst.region == kEur);
        CHECK(Slurp(DataOf(saves, kEur) / "user1") == SampleRecord(81408, 'A'));
    }

    // back to the American game: the American places are empty, so it moves back
    rq.region = kUsa;
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::updated && read_installed(p, &inst) && inst.region == kUsa && inst.set_name == "HeavenfallBeta-android-USA.hfpatch");
    CHECK(Slurp(DataOf(saves, kUsa) / "user1") == SampleRecord(81408, 'A') && !fs::exists(DataOf(saves, kEur)));
    CHECK(take_region_notice(p, true) == "Tu partida pasó al juego americano (hay una copia en save_backups/region).");

    // both games with hunters: nothing moves, the notice says how to bring one into the other
    CheckedRegion(saves, kEur, "E", 1);
    rq.region = kEur;
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::updated && read_installed(p, &inst) && inst.region == kEur);
    CHECK(Slurp(DataOf(saves, kUsa) / "system") == SampleRecord(512, 'A') && Slurp(DataOf(saves, kEur) / "system") == SampleRecord(512, 'E'));
    CHECK(take_region_notice(p, false) == "Each game keeps its own save; System, Your game, Import brings one into the other.");
    const int copies = Count(fs::path(p.region_backups));
    CHECK(copies == 2);

    // offline with a change of region: the mod in place is the other region's, so it must not play (wrong_region); nothing
    // of the record nor of the saves changes, and no notice
    const std::string kept = Slurp(p.installed_file());
    _putenv_s("MH4UHF_TEST_API", "http://127.0.0.1:1");
    rq.region = kUsa;
    c = Captured();
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::failed && o.offline && o.installed && o.wrong_region && o.installed_region == kEur);
    CHECK(Slurp(p.installed_file()) == kept && !fs::exists(p.region_notice_file()) && Count(fs::path(p.region_backups)) == copies);
    CHECK(Slurp(DataOf(saves, kUsa) / "system") == SampleRecord(512, 'A') && Slurp(DataOf(saves, kEur) / "system") == SampleRecord(512, 'E'));
    // the same game as the mod's, offline: it plays
    rq.region = kEur;
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::up_to_date && o.offline && !o.wrong_region);

    // a release with no set for the folder's region: refused, the mod in place the other region's (wrong_region)
    _putenv_s("MH4UHF_TEST_API", server.base().c_str());
    Publish(server, fixtures, "v0.5.1", {{"HeavenfallBeta-android-EUR.hfpatch", "android.hfpatch"}, {"HeavenfallBeta-3ds-shared.hfpack", "shared.hfpack"}});
    rq.region = kUsa;
    o = update(rq, c, nullptr);
    CHECK(o.result == Result::failed && !o.offline && o.wrong_region && o.error == "This release has no mod for your game");
    CHECK(Slurp(p.installed_file()) == kept);

    // --mount takes the folder's region the same way
    Publish(server, fixtures, "v0.5.2", both);
    {
        MountArgs m;
        std::string w;
        mount_args({"--mount", "--game-folder", "G"}, &m, &w);
        const fs::path out_file = work / "rc_mount_out.txt";
        std::FILE* out = _wfopen(out_file.wstring().c_str(), L"wb");
        LineReport report(out, nullptr);
        CHECK(mount(m, p, game, upd, kUsa, false, "1.2.0", report) == 0);
        std::fclose(out);
        CHECK(read_installed(p, &inst) && inst.region == kUsa && inst.mod_version == "v0.5.2" && Slurp(out_file).find("@@error") == std::string::npos);
        CHECK(take_region_notice(p, false) == "Each game keeps its own save; System, Your game, Import brings one into the other.");
    }
    _putenv_s("MH4UHF_TEST_API", "");
}

int main(int argc, char** argv) {
    if (argc > 3 && std::string(argv[1]) == "--log-child") return LogChild(argv[2], argv[3]);
    const fs::path work = fs::absolute(fs::path(argc > 1 ? argv[1] : "pc_home_work"));
    const fs::path fixtures = fs::path(argc > 2 ? argv[2] : "fixtures");
    saves::disk::Discard(work);  // (this test's own folder, including its long paths)
    fs::create_directories(work);
    installed_json();
    editions_and_variants();
    plans();
    mod_code(work);
    swaps(work);
    backups_flags_order(work);
    region_saves(work);
    arguments();
    run_lock(work);
    small_things(work);
    updates(work, fixtures);
    save_choices(work/"choices");
    save_answers_end(work/"choices");
    extra_copies(work/"extras");
    numbered_copies(work/"numbered");
    import_and_restore(work/"import_restore");
    copy_that_fails(work/"copy_fails");
    region_change(work, fixtures);
    std::printf("pc_home_test: %d failed\n", failures);
    return failures;
}
