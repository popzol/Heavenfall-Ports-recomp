// Heavenfall for PC: the program's own update, as Heavenfall's installer updates itself (core/install/self_update.py,
// docs/install/installer.md "Updating"), without a question and without a console: at the start, before anything else, the
// latest release of the app's repository (pc_release.h) is asked for; a newer one's zip is downloaded, checked, unpacked
// beside the program, and its files take the program's places, the new program answering `--version` with the release's
// tag before it counts. Offline, or any failure: the program goes on with what it has and says why in the log.
//
// The rules, learned from real failures of the installer's:
//   * One update at a time (.update_lock, a lock that goes when the process ends, however it ends).
//   * The zip is checked before anything is written: one top folder, no name leaving it (absolute, "..", a drive, a
//     backslash), no link, no name Windows cannot write, no two names that are one file, the program's own files in it.
//     Only those files are unpacked, into .update_new/, and reach the disk before any rename.
//   * .update_journal.json is written before the first rename; deleting it is the commit point. Until then each old file
//     waits as <name>.old. A failure, or a new program that does not answer `--version` with the tag, puts everything
//     back. An update the power or a crash cut is undone at the next start (recover), before anything else, even with the
//     program's own exe gone; only the program's own names are ever undone, whatever the journal says.
//   * A move Windows refuses (a virus scanner or the indexer holding a new file) is tried again for a minute.
//   * A running exe can be renamed but not deleted: its .old is deleted at the next start, with every other leftover.
// Never during a game: it runs at the start only. The glue with the window and the restart is pc_updates.cpp.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace pcself {

// A part of the program a release carries: a file, or a folder of files
struct Item {
    std::string name;
    bool dir = false;
    bool required = true;  // a zip without it is refused
};
// MH4UHeavenfallPC.exe, SDL3.dll, zigcc.exe, builder_tools.zip, code_library_id.txt, README.txt, cheats/, licenses/
std::vector<Item> default_items(const std::string& exe_name);

struct Config {
    std::string dir;  // the program's folder (UTF-8, where the exe is)
    std::string exe_name = "MH4UHeavenfallPC.exe";
    std::string repository = "popzol/Heavenfall-Ports-recomp";
    std::string release_file = "Heavenfall-release.json";
    std::string asset_name = "MH4UHeavenfallPC-windows.zip";
    std::string top_folder = "MH4UHeavenfallPC";  // the zip's one folder
    std::string current_version;                   // MH4U_APP_VERSION
    bool spanish = false;
    std::vector<Item> items;  // empty: default_items(exe_name)
    int rename_seconds = 60;  // a refused move is tried again for this long
    int run_seconds = 30;     // the new program's `--version` is waited for this long
    std::function<void(const std::string&)> log;                        // a line for the log (none: nowhere)
    std::function<void(const std::string& text, int percent)> progress;  // what the start screen shows (none: nothing)
    // Runs `<exe> --version`: true when it exited 0, `*out` its standard output. none: the real program is run.
    std::function<bool(const std::string& exe, std::string* out)> run_version;
};

// Before anything else at the start: an interrupted update undone, then the leftovers (<name>.old, .update_new,
// .update_dl) deleted. Returns true when the program's own exe was put back, so the running one is not the file at its
// place any more and the caller starts the program again and ends.
bool recover(const Config& config);

enum class Kind {
    up_to_date,  // nothing newer (or the check is off)
    skipped,     // not done, and the program goes on as it is: `why` says why (offline, a refused release, a lock...)
    updated      // the files are the new version's and it answered `--version`: start the program again
};
struct Result {
    Kind kind = Kind::skipped;
    std::string tag;  // the release's
    std::string why;  // for the log, English
};
// One update, if a newer release is out (nothing is changed otherwise)
Result update(const Config& config);

// The messages the start screen shows, in the player's language
std::string text_checking(bool spanish);
std::string text_downloading(bool spanish);
std::string text_installing(bool spanish);
std::string text_restarting(bool spanish);

}  // namespace pcself
