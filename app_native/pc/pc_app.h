// MH4U for PC: the PC program's own parts (pc/*.cpp), between its main (pc_main.cpp), the game folder screen
// (pc_launcher.cpp) and what the Android app's Java side does (pc_platform.cpp).
//
// The program's folders. Its home, MH4U_HOME or else the folder MH4UHeavenfallPC.exe is in (as MHGU for PC's), holds what Android
// keeps in the app's external folder: mh4u-app.ini (the app's settings), log.txt (and the two before it), game_folder.txt
// (the game folder chosen), game/ (the small files read from the game and its update: exheader, code, icon, source.txt;
// the RomFS is read in place from the player's files) and user/ (mh4u.ini, the system's data, the caches, the DLC
// imported). The save (the console's SD card, sdmc/) is in the save folder: the game's own, %APPDATA%\MH4UHeavenfallPC (the player's
// own folder whatever folder MH4UHeavenfallPC.exe is unpacked to, as MHGU for PC's %APPDATA%\MHGURecomp), or the one chosen in the
// settings (Save folder: save_folder.txt in the home names it, as on Android); the saves an import or a change of save
// folder replaces are kept in %APPDATA%\MH4UHeavenfallPC\save_backups. Tests: with MH4U_HOME the game's own save folder is
// <home>/user and the backups <home>/save_backups; MH4U_SAVE_FOLDER stands in for a folder chosen.
#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <utility>
#include <vector>

struct PcPaths {
    std::string exe_dir;      // MH4UHeavenfallPC.exe's folder (UTF-8, no slash at the end)
    std::string home;         // the program's own files (above)
    std::string game_files;   // <home>/game
    std::string user;         // <home>/user
    std::string save_folder;  // the folder that holds sdmc/ (the game's own or the one chosen)
    std::string own_saves;    // the game's own save folder (%APPDATA%/MH4UHeavenfallPC)
    std::string backups;      // save_backups (in the game's own save folder)
};
const PcPaths& pc_paths();
// The program's name, as a window's title and a message's say it
constexpr const char* kPcTitle = "MH4U Heavenfall PC";
// The save folder read again (after a change of save folder was applied: pc_files.cpp)
void pc_paths_reload_saves();
// The game folder the game runs from (UTF-8; "" before one is chosen)
std::string pc_game_folder();

// The code library this program runs with (pc.cmake's MH4U_PC_CODE_ID: mh4n tools/build_game.py --print-id --pc)
constexpr const char* kPcLibrary = "mh4u_code_native.dll";
constexpr const char* kPcLibraryId = "mh4u_code_native.id";

// A game folder as the player made it: the game (.3ds, .cci or .cxi) and its update (.cia), both decrypted and of one
// region (the American game with its 1.3.0 update, the European one with its 1.1.0 update), the code library
// (mh4u_code_native.dll and its .id) and, if wanted, mods/ and textures/. What is in it, and what is wrong.
struct PcGameFolder {
    std::string folder;              // UTF-8, as chosen
    std::string base, update;        // the game and its update ("" when missing; both "" when they are of two regions)
    std::string region;              // their region, hfhome::kUsa or kEur, by their titles ("" no game nor update). With both
                                     // regions' pairs in the folder, the one installed.json names (else the American)
    std::string library;             // mh4u_code_native.dll ("" when missing)
    std::string library_id;          // its id (the one inside it, else the .id file's; "" none)
    std::string problem;             // what keeps it from being played, in the player's language ("" none)
    bool library_problem = false;    // it is only the code library: missing, or made with other tools
    bool both_regions = false;       // --mount cannot tell which pair the installer intended

    bool has_game_pair() const {
        return !base.empty() && !update.empty() && (problem.empty() || library_problem);
    }

    bool can_mount() const { return has_game_pair() && !both_regions; }
};
// MH4U_CODE_LIBRARY=<a mh4u_code_native.dll elsewhere> (a test) stands in for a library the folder doesn't have.
PcGameFolder pc_look_at_folder(const std::string& folder, bool spanish);
// The id a code library carries inside itself (the exported rc_library_id that tools/game_version.py writes, the same as
// its .id file's), read from the DLL's export table without loading it; "" for one made before the tools wrote it.
std::string pc_library_id_inside(const std::string& dll);

// The game folder screen (Android's GameFolderActivity, as MHGU for PC's launcher): a window of its own before the game's.
// `current`: the folder known so far ("" none) as pc_look_at_folder saw it. Returns the folder chosen, playable, or ""
// when the player left. MH4U_LAUNCHER_PICK=<folder> (a test) answers the folder dialog; MH4U_LAUNCHER_SHOT=<file.png>
// saves the screen once a folder is checked, MH4U_LAUNCHER_PLAY=1 then plays it (or leaves when it can't be played), =0
// leaves. `open_builder`: straight on the builder's page (F1, System, Game code, Build the game code: --builder).
// MH4U_LAUNCHER_SCRIPT (a test) works the screen and the builder's page as a player would (pc_launcher.cpp ScriptSteps).
std::string pc_launcher(const PcGameFolder& current, bool spanish, bool open_builder = false);

// The settings' actions GameActivity does on Android (app_jni.h's app_call_activity): true when the PC did it.
bool pc_action(const char* method);
// Those that are files and folders (pc_files.cpp: the log's folder, the saves, mods and cheats, DLC and event quests, the
// licenses, the textures' folder): true when it is one of them
bool pc_files_action(const std::string& method);
// Before the game starts, with its files ready (pc_files.cpp): a change of save folder, a save and event quests imported
// (each waits for the next start, as on Android), and the game folder's mods/ into the user folder. What the player has to
// be told: {title, text} pairs.
bool pc_save_choice(bool es);  // false: closed without an answer
std::vector<std::pair<std::string, std::string>> pc_files_before_game(const std::string& game_folder);
// BEGIN heavenfall: the modes with no window and no game, run before SDL starts (pc_files.cpp). `find_paths` makes pc_paths()
// ready; it is called only by the modes that need the program's folders. Each mode writes `@@stage <word>`, `@@progress <0-100>`
// and `@@error <one line>` lines on the standard output and returns 0 (done), 1 (failed) or 2 (bad arguments); -1: no
// such mode in the arguments, the program goes on to its window.
//   --version             the program's version
//   --import-save <dir>   Import save without its questions: the save in <dir> (the folders the menu accepts) in place of
//                         the current one, which is copied to save_backups first
//   --undo-import         Undo the import without its question: the newest save_backups copy an import kept comes back
int pc_cli(int argc, char** argv, void (*find_paths)());
// Undo the import (System, Your game): true while a copy an import kept can be given back
bool pc_save_undo_available();
// END heavenfall
// BEGIN heavenfall: the program's own update (pc_updates.cpp, pc_selfupdate.h), replacing upstream's notice that only opened
// its page. Called once, at the start, before the mod's update and before anything of the game: an update the power cut is
// undone and the leftovers deleted; then, unless [Interface] Updates is off, the latest release of the app's repository
// replaces the program's files if it is newer and the new program answers --version with its tag. Returns true when the
// program started itself again as the new version: the caller ends at once, doing nothing else. Offline or any failure:
// false, the program goes on as it is, the log says why. `progress` (none: nothing shown) gets what the start screen shows,
// in the player's language, and a percent; it is called on the calling thread.
using PcStartProgress = std::function<void(const std::string& text, int percent)>;
// `cancel` (none: never): true when the start screen was closed; the update is stopped while nothing is changed, and one past
// that point is finished but the new version is not started (it runs at the next start): false.
bool pc_self_update(bool spanish, const PcStartProgress& progress, const std::atomic<bool>* cancel = nullptr);
// The environment variable a process started after the program's own update sets for the new one: its log goes on in the
// file the old one wrote (appended, not truncated)
constexpr const char* kLogAppend = "MH4U_LOG_APPEND";
// END heavenfall
// The game folder screen was asked for from the settings (Game folder): the game closes and the program starts again on it
bool pc_restart_requested();
// Frame generation's cadence (pc_platform.cpp's present_pacing_cadence): the vsyncs a game frame takes, set each frame by
// the main loop (1: none made)
void pc_set_cadence(int n);

// The error screen when the game crashes (pc_crash.cpp; crash_screen.h's on the PC): the handlers (crash_screen_install),
// a lost GPU device (crash_screen_device_lost), the game's own end with an error (pc_crash_open), each opening the screen
// as MH4UHeavenfallPC.exe --crashed=<why>, which pc_crash_screen shows for the session's log.txt
void pc_crash_install();
void pc_crash_device_lost(const char* where);
void pc_crash_open(const char* why);
int pc_crash_screen(const std::string& why, bool spanish);
// A message in the game folder screen's look (pc_launcher.cpp, the error screen's): the title in the band, the text, and
// buttons: `wide` each on a row of its own, `pair` side by side at the bottom. The one chosen (wide's in order, then
// pair's), -1 when the window was closed. shot (a test): the screen saved to that PNG after a few frames, then -1.
int pc_message_screen(const std::string& title, const std::string& text, const std::vector<std::string>& wide,
                      const std::vector<std::string>& pair, bool spanish, const char* shot = nullptr);
// (1.2) The same screen with work going on under its text (the in-app update's download): poll() each frame gives the
// line under a bar and the bar's fill (0 to 1, below 0 none), and false once the work is over (then the answer is -2);
// the pair of buttons stays (Cancel)
int pc_work_screen(const std::string& title, const std::string& text, const std::function<bool(std::string*, float*)>& poll,
                   const std::vector<std::string>& pair, bool spanish, const char* shot = nullptr);
