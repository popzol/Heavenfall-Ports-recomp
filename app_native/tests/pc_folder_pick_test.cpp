// Host tests of pc/pc_folder_pick.h (B563: which of a game folder's dumps the PC's game folder screen takes): plain
// C++17, no framework. Build and run: app_native/tests/run_tests.sh
#include <cstdio>
#include <string>
#include <vector>

#include "../pc/pc_folder_pick.h"
#include "../pc/pc_app.h"

static int failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

using pc_folder_pick::Best;
using pc_folder_pick::Dump;
using pc_folder_pick::Kind;
using pc_folder_pick::Problem;

static Dump update(const char* name, int region, const std::string& exefs, bool whole = true, bool decrypted = true) {
    Dump d;
    d.path = d.name = name;
    d.kind = Kind::Update;
    d.region = region;
    d.exefs = exefs;
    d.whole = whole;
    d.decrypted = decrypted;
    return d;
}

static Dump game(const char* name, int region, bool whole = true, bool decrypted = true) {
    Dump d;
    d.path = d.name = name;
    d.region = region;
    d.whole = whole;
    d.decrypted = decrypted;
    return d;
}

static const std::string USA = pc_folder_pick::kUsaUpdateExefs, EUR = pc_folder_pick::kEurUpdateExefs,
                         OTHER = "11" + USA.substr(2);

int main() {
    // A missing library can be built. An invalid pair cannot, and a mount must never guess between regions.
    {
        PcGameFolder folder;
        folder.base = "game.3ds";
        CHECK(!folder.can_mount());
        folder.update = "update.cia";
        folder.problem = "wrong update";
        CHECK(!folder.has_game_pair() && !folder.can_mount());
        folder.problem = "missing library";
        folder.library_problem = true;
        CHECK(folder.can_mount());
        folder.both_regions = true;
        CHECK(folder.has_game_pair() && !folder.can_mount());
    }
    // catches the first update of the folder's listing being taken over the right one beside it: another version (an
    // update of other code), a copy cut short and an encrypted copy all listed before it
    {
        std::vector<Dump> d = {update("MH4U update v1.1.cia", 0, OTHER), update("locked.cia", 0, "", true, false),
                               update("update (1).cia", 0, USA, false), update("update.cia", 0, USA),
                               update("zz.cia", 0, OTHER)};
        const int best = Best(d, Kind::Update, 0);
        CHECK(best == 3);
        CHECK(pc_folder_pick::ProblemOf(d[best]) == Problem::None);
    }
    // without the right one, the best is what is nearest to it, and its problem is said
    {
        std::vector<Dump> d = {update("a.cia", 0, OTHER), update("b.cia", 0, USA, false)};
        CHECK(Best(d, Kind::Update, 0) == 1);
        CHECK(pc_folder_pick::ProblemOf(d[1]) == Problem::Cut);
        std::vector<Dump> e = {update("a.cia", 0, OTHER), update("b.cia", 0, USA, true, false)};
        CHECK(Best(e, Kind::Update, 0) == 1);
        CHECK(pc_folder_pick::ProblemOf(e[1]) == Problem::Encrypted);
        std::vector<Dump> o = {update("a.cia", 0, OTHER)};
        CHECK(pc_folder_pick::ProblemOf(o[Best(o, Kind::Update, 0)]) == Problem::OtherVersion);
        CHECK(pc_folder_pick::ProblemOf(update("cut other.cia", 0, OTHER, false)) == Problem::OtherVersion);
    }
    // catches the American update's code taken for the European update, and the other way around
    {
        CHECK(pc_folder_pick::ProblemOf(update("u.cia", 1, EUR)) == Problem::None);
        CHECK(pc_folder_pick::ProblemOf(update("u.cia", 1, USA)) == Problem::OtherVersion);
        CHECK(pc_folder_pick::ProblemOf(update("u.cia", 0, EUR)) == Problem::OtherVersion);
    }
    // the game: a whole decrypted copy over a cut one over an encrypted one, whatever the order; regions apart
    {
        std::vector<Dump> d = {game("a.3ds", 0, true, false), game("b.3ds", 0, false), game("c.3ds", 0), game("d.3ds", 1)};
        CHECK(Best(d, Kind::Game, 0) == 2);
        CHECK(Best(d, Kind::Game, 1) == 3);
        std::vector<Dump> e = {game("a.3ds", 0, true, false), game("b.3ds", 0, false)};
        CHECK(Best(e, Kind::Game, 0) == 1);
        CHECK(Best(e, Kind::Update, 0) == -1);
        CHECK(Best(e, Kind::Game, 1) == -1);
    }
    // equals: the first (the folder is sorted by name before)
    {
        std::vector<Dump> d = {update("a.cia", 0, USA), update("b.cia", 0, USA)};
        CHECK(Best(d, Kind::Update, 0) == 0);
        CHECK(pc_folder_pick::At(d, "b.cia") == &d[1]);
        CHECK(pc_folder_pick::At(d, "c.cia") == nullptr);
    }
    // the log's line says what a copy is and what is wrong with it (catches a log that hides why a copy was not taken)
    {
        const std::string cut = pc_folder_pick::LogLine(update("update (1).cia", 0, USA, false), 1234);
        CHECK(cut.find("update (1).cia (1234 bytes): update usa decrypted cut") == 0);
        CHECK(cut.find("code 12441523058b231b") != std::string::npos);
        CHECK(cut.find("CUT SHORT") != std::string::npos);
        CHECK(pc_folder_pick::LogLine(update("old.cia", 0, OTHER), 1).find("ANOTHER VERSION") != std::string::npos);
        CHECK(pc_folder_pick::LogLine(game("g.3ds", 1, true, false), 1).find("game eur encrypted whole -> ENCRYPTED") !=
              std::string::npos);
        CHECK(pc_folder_pick::LogLine(game("g.3ds", 0), 1).find("-> usable") != std::string::npos);
    }
    if (failures == 0) std::printf("pc_folder_pick_test: all passed\n");
    return failures;
}
