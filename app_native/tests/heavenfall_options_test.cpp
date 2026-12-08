// Host tests of heavenfall_options.h (the settings panel's Heavenfall page: the options file, the variant the options need,
// the one-screen decision by the installed variant): plain C++17, no framework. Build and run: app_native/tests/run_tests.sh
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

#include "../heavenfall_options.h"

static int failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

using hfopt::Options;

static Options make(bool single, int hud, bool layered = true, bool jukebox = true, bool cheats = false) {
    Options o;
    o.single_screen = single, o.hud_size = hud, o.layered_gear = layered, o.jukebox = jukebox, o.cheats = cheats;
    return o;
}

static std::string slurp(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream all;
    all << in.rdbuf();
    return all.str();
}

int main() {
    // the defaults are the asked ones: Single Screen on, HUD 100, Layered Gear on, Jukebox on, Cheats off; the installer's
    // switches as Heavenfall Beta's installer has them: by rank, the Exchange, MH XX's songs and the quality-of-life
    // options on, the prologue's skip off
    {
        Options d;
        CHECK(d.single_screen && d.hud_size == 100 && d.layered_gear && d.jukebox && !d.cheats);
        CHECK(d.layered_by_rank && d.rare_exchange && d.jukebox_xx && !d.skip_intro && d.quality_of_life);
        // Heavenfall's Caravan quests in the Hall and Scene skip (4u-native 1.0.2.6's features, made Heavenfall's own): the
        // Caravan's off, as in the installer; Scene skip on
        CHECK(!d.caravan_in_hall && d.scene_skip);
        CHECK(hfopt::variant(d).empty());
    }

    // every switch but Single Screen applies when the game starts again (the page offers the restart for it); the HUD size
    // and Single Screen need another version of the mod instead
    {
        bool Options::*switches[] = {&Options::layered_gear, &Options::jukebox, &Options::cheats, &Options::layered_by_rank,
                                     &Options::rare_exchange, &Options::jukebox_xx, &Options::skip_intro,
                                     &Options::quality_of_life, &Options::caravan_in_hall, &Options::scene_skip};
        for (bool Options::*field : switches) {
            Options changed;
            changed.*field = !(changed.*field);
            CHECK(hfopt::run_time_differs(Options(), changed));
            CHECK(changed != Options());
            CHECK(hfopt::variant(changed).empty());  // (no variant: the same mod)
        }
        CHECK(!hfopt::run_time_differs(Options(), make(false, 70)));
        CHECK(!hfopt::run_time_differs(Options(), Options()));
    }

    // what greys a switch: the game turns the Exchange and by rank off with Layered Gear, the Jukebox and the prologue's
    // skip with the quality-of-life options, MH XX's songs with the Jukebox, with those options, or in a set without MH XX
    {
        using hfopt::Needs;
        Options o;
        CHECK(hfopt::layered_by_rank_needs(o) == Needs::nothing && hfopt::rare_exchange_needs(o) == Needs::nothing);
        CHECK(hfopt::jukebox_needs(o) == Needs::nothing && hfopt::skip_intro_needs(o) == Needs::nothing);
        CHECK(hfopt::jukebox_xx_needs(o, true) == Needs::nothing);
        CHECK(hfopt::jukebox_xx_needs(o, false) == Needs::xx_set);
        o.layered_gear = false;
        CHECK(hfopt::layered_by_rank_needs(o) == Needs::layered_gear && hfopt::rare_exchange_needs(o) == Needs::layered_gear);
        CHECK(hfopt::jukebox_needs(o) == Needs::nothing);  // (Layered Gear holds no other switch)
        o = Options();
        o.jukebox = false;
        CHECK(hfopt::jukebox_xx_needs(o, true) == Needs::jukebox);
        CHECK(hfopt::skip_intro_needs(o) == Needs::nothing);
        o.quality_of_life = false;
        CHECK(hfopt::jukebox_needs(o) == Needs::quality_of_life && hfopt::skip_intro_needs(o) == Needs::quality_of_life);
        CHECK(hfopt::jukebox_xx_needs(o, true) == Needs::quality_of_life);
        CHECK(hfopt::layered_by_rank_needs(o) == Needs::nothing && hfopt::rare_exchange_needs(o) == Needs::nothing);
    }

    // installed.json says whether its set was made with MH XX; no record, a cut one or another value is none
    CHECK(hfopt::installed_xx("{\"edition\":\"beta\",\"xx\":true,\"variant\":\"HUD80\"}"));
    CHECK(hfopt::installed_xx("{\"xx\" : true}"));
    CHECK(!hfopt::installed_xx("{\"xx\":false}"));
    CHECK(!hfopt::installed_xx("{\"edition\":\"beta\"}"));
    CHECK(!hfopt::installed_xx(""));
    CHECK(!hfopt::installed_xx("{\"xx\":"));
    CHECK(!hfopt::installed_xx("{\"xx\":tr"));

    // the variant the options need: H4's names; no HUD size without Single Screen; the run-time options choose none
    CHECK(hfopt::variant(make(true, 100)) == "");
    CHECK(hfopt::variant(make(true, 90)) == "HUD90");
    CHECK(hfopt::variant(make(true, 80)) == "HUD80");
    CHECK(hfopt::variant(make(true, 70)) == "HUD70");
    CHECK(hfopt::variant(make(true, 60)) == "HUD60");
    CHECK(hfopt::variant(make(false, 100)) == "TwoScreens");
    // the HUD size an installed variant draws at, which the item bar's touch zone takes from the start (the break: the zone
    // stayed at the game's size until a monster was targeted, over a smaller bar)
    CHECK(hfopt::variant_hud_size("") == 100);
    CHECK(hfopt::variant_hud_size("HUD90") == 90);
    CHECK(hfopt::variant_hud_size("HUD60") == 60);
    CHECK(hfopt::variant_hud_size("TwoScreens") == 100);
    CHECK(hfopt::variant_hud_size("HUD55") == 100);  // (not a size the page offers: the game's own)
    CHECK(hfopt::variant_hud_size("HUDxx") == 100);
    CHECK(hfopt::variant(make(false, 60)) == "TwoScreens");
    CHECK(hfopt::variant(make(true, 100, false, false, true)).empty());
    CHECK(hfopt::valid_hud(70) && !hfopt::valid_hud(75) && !hfopt::valid_hud(0));

    // the page says "needs another version" exactly when the installed variant is not the options' one
    CHECK(!hfopt::needs_other_version(make(true, 100), ""));
    CHECK(hfopt::needs_other_version(make(true, 80), ""));
    CHECK(!hfopt::needs_other_version(make(true, 80), "HUD80"));
    CHECK(hfopt::needs_other_version(make(true, 100), "HUD80"));  // back to the default is a version too
    CHECK(hfopt::needs_other_version(make(false, 100), "HUD80"));
    CHECK(!hfopt::needs_other_version(make(false, 70), "TwoScreens"));

    // installed.json's variant: absent is the default's; a name that is not letters and digits is none
    CHECK(hfopt::installed_variant("{\"edition\":\"beta\",\"variant\":\"HUD80\",\"x\":1}") == "HUD80");
    CHECK(hfopt::installed_variant("{\"variant\": \"TwoScreens\"}") == "TwoScreens");
    CHECK(hfopt::installed_variant("{\"edition\":\"beta\"}") == "");
    CHECK(hfopt::installed_variant("") == "");
    CHECK(hfopt::installed_variant("{\"variant\":\"../x\"}") == "");
    CHECK(hfopt::installed_variant("{\"variant\":") == "");
    CHECK(hfopt::installed_variant("{\"variant\":\"HUD80") == "");

    // which mod draws the touch screen's menus on the top screen: Heavenfall's with Single Screen off does not
    CHECK(!hfopt::menus_on_top(false, false, ""));                  // no code mod
    CHECK(hfopt::menus_on_top(false, true, ""));                    // Heavenfall's single screen
    CHECK(hfopt::menus_on_top(false, true, "HUD70"));
    CHECK(!hfopt::menus_on_top(false, true, "TwoScreens"));         // Single Screen off: the touch screen stays in view
    CHECK(hfopt::menus_on_top(true, false, ""));                    // another code mod's single screen
    CHECK(hfopt::menus_on_top(true, true, "TwoScreens"));           // another one beside Heavenfall's two screens
    CHECK(!hfopt::menus_on_top(false, false, "TwoScreens"));        // a leftover record with no code mod on

    // the file's text: what the Java side reads (HeavenfallOptionsTest reads the same string)
    CHECK(hfopt::to_json(Options()) == "{\"format\":1,\"single_screen\":true,\"hud_size\":100,\"layered_gear\":true,\"jukebox\":true,\"cheats\":false,"
                                       "\"layered_by_rank\":true,\"rare_exchange\":true,\"jukebox_xx\":true,\"skip_intro\":false,\"quality_of_life\":true,"
                                       "\"caravan_in_hall\":false,\"scene_skip\":true}");
    {
        Options o = make(false, 70, false, true, true);
        o.layered_by_rank = false, o.rare_exchange = true, o.jukebox_xx = false, o.skip_intro = true, o.quality_of_life = false;
        o.caravan_in_hall = true, o.scene_skip = true;
        CHECK(hfopt::parse(hfopt::to_json(o)) == o);
        CHECK(hfopt::to_json(o) == "{\"format\":1,\"single_screen\":false,\"hud_size\":70,\"layered_gear\":false,\"jukebox\":true,\"cheats\":true,"
                                   "\"layered_by_rank\":false,\"rare_exchange\":true,\"jukebox_xx\":false,\"skip_intro\":true,\"quality_of_life\":false,"
                                   "\"caravan_in_hall\":true,\"scene_skip\":true}");
        // a file the earlier app wrote (without the installer's switches) keeps them at their defaults
        CHECK(hfopt::parse("{\"format\":1,\"single_screen\":false,\"hud_size\":70,\"layered_gear\":false,\"jukebox\":true,\"cheats\":true}") ==
              make(false, 70, false, true, true));
    }
    // a text that is none, cut, foreign or has wrong values reads as the defaults key by key
    CHECK(hfopt::parse("") == Options());
    CHECK(hfopt::parse("not json") == Options());
    CHECK(hfopt::parse("{\"single_screen\":tru") == Options());
    CHECK(hfopt::parse("{\"hud_size\":75}") == Options());
    CHECK(hfopt::parse("{\"hud_size\":\"80\"}") == Options());
    CHECK(hfopt::parse("{\"hud_size\":80,\"cheats\":true}") == make(true, 80, true, true, true));
    CHECK(hfopt::parse("{ \"single_screen\" : false , \"jukebox\" : false }") == make(false, 100, true, false));
    CHECK(hfopt::parse("{\"jukebox\":\"yes\"}") == Options());
    CHECK(hfopt::parse("{\"skip_intro\":1,\"quality_of_life\":\"false\"}") == Options());
    CHECK(hfopt::parse("{\"caravan_in_hall\":0,\"scene_skip\":\"false\"}") == Options());
    {  // (the two new switches read on their own; a file without them has them at their defaults)
        Options o;
        o.caravan_in_hall = true;
        CHECK(hfopt::parse("{\"caravan_in_hall\": true}") == o);
        o = Options();
        o.scene_skip = false;
        CHECK(hfopt::parse("{\"scene_skip\":false,\"jukebox\":true}") == o);
    }
    {
        Options o;
        o.skip_intro = true, o.rare_exchange = false;
        CHECK(hfopt::parse("{\"skip_intro\": true, \"rare_exchange\" : false}") == o);
    }

    // the file: written whole (no temporary file left), replaced, and read back
    {
        const char* tmp = std::getenv("TMPDIR");
        const std::string dir = tmp && *tmp ? tmp : "/tmp";
        const std::string path = dir + "/heavenfall_options_test.json";
        std::remove(path.c_str());
        CHECK(hfopt::read(path) == Options());  // not there: the defaults
        const Options first = make(true, 90, true, false, false), second = make(false, 100, false, true, true);
        CHECK(hfopt::write(path, first) && hfopt::read(path) == first);
        CHECK(hfopt::write(path, second) && hfopt::read(path) == second);
        CHECK(slurp(path) == hfopt::to_json(second));
        CHECK(slurp(path + ".tmp").empty());  // (no temporary file beside it)
        CHECK(!hfopt::write(dir + "/no_such_folder_x/heavenfall_options.json", first));
        // the paths come from the app's files folder; installed.json is in its heavenfall/ folder
        hfopt::files_dir() = dir;
        CHECK(hfopt::options_path() == dir + "/heavenfall_options.json");
        CHECK(hfopt::installed_path() == dir + "/heavenfall/installed.json");
        CHECK(hfopt::installed_variant_now().empty());  // no installed.json there
        std::remove(path.c_str());
    }

    if (failures == 0) std::printf("all passed\n");
    return failures;
}
