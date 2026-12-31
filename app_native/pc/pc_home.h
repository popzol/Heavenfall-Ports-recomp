// Heavenfall for PC: the mod's install and update, what the Android app's Java side does for Heavenfall Beta (Editions,
// Variants, Installed, UpdatePlan, UpdateRunner, ModBuilder, ModSwap, ModCode, UpdateBackups, HeavenfallFlags, ModOrder)
// in C++, with no SDL so a host test builds it (tests/pc_home_test.cpp). The program runs it at each start, before the
// code library and the game (pc_main.cpp, its start screen in pc_launcher.cpp), and `--mount` runs the same update with
// no window (an installer's).
//
//   <home>/heavenfall/                 Heavenfall's own files
//       heavenfall_options.json        the settings panel's Heavenfall page (heavenfall_options.h)
//       installed.json                 what is installed, format 2 of Installed.java (the same keys, the same rules)
//       xx_path.txt                    MH XX's .3ds the player gave (one UTF-8 line; none: the sets without MH XX)
//       mh4g_path.txt                  Monster Hunter 4G 1.2's, the same way (none: the sets without its exclusives)
//       downloads/                     the release's files while an update runs (<name>.part goes on after a cut)
//   <home>/user/load/mods/Heavenfall   the mod (content.h kLauncherMod), always on in load_order.txt
//       .heavenfall-staging, .heavenfall-old beside it: the new mod made aside, the old one set aside while they swap
//   <save backups>/update/             the save's copy before an update (UpdateBackups.java: one kept, latest.txt)
//   the save's extdata user/ folders   hfcheat and hfoption, written from the options at each start (HeavenfallFlags.java)
//
// An update: the edition's latest release (pc_release.h), the plan (a newer release, MH XX added or gone, another
// variant, a mod that is missing or not the one recorded), the save copied, the sets downloaded, the applier
// (heavenfall/jni/hf_core.h) making the mod in the staging folder, its code checked, the swap, installed.json. The code
// library is the caller's (pc_builder.h): library_state says whether it is good for the installed mod, record_library
// writes the library made into installed.json. The game folder's game chooses the region (the American or the European
// game) and so the sets; a game of the other region than installed.json's makes the mod again, drops the library's record
// (it is built again) and moves the save to the new region's places (save_move_for_region).
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "heavenfall_options.h"
#include "pc_release.h"

namespace hfhome {

// The mod's folder name in load/mods (content.h's kLauncherMod: pc_main.cpp checks they are the same)
inline constexpr const char* kModName = "Heavenfall";

// ---- one program at a time: the window (its start and the game it plays), --mount, --import-save and --undo-import each
// write the program's folders, and two at once would break them (two updates in one staging folder; a mod swapped or a save
// replaced under a running game). Each holds this lock for as long as it works (a lock file in <home>/heavenfall that
// Windows frees when the process ends, however it ends); the window holds it while the game plays. A mode that cannot take
// it ends with the exit code below and says so in the player's language
inline constexpr int kExitRunning = 3;
class RunLock {
public:
    RunLock() = default;
    RunLock(const RunLock&) = delete;
    RunLock& operator=(const RunLock&) = delete;
    ~RunLock() { release(); }
    // Takes the lock of the folder `dir` (<home>/heavenfall), waiting up to `wait_ms` for the one who has it. False: someone
    // else holds it. A folder that cannot be written has no lock to take: true, held() false
    bool take(const std::string& dir, int wait_ms);
    bool held() const { return handle_ != nullptr; }
    void release();
private:
    void* handle_ = nullptr;
};
// The language of the command-line modes' lines: the installer's, from the environment variable MH4UHF_LANG ("es" or "en"),
// else `program_es` (the program's own). An environment variable, not an argument: an older program ignores it
bool cli_language(bool program_es);
// "MH4U Heavenfall PC is open ...: close it first" (the @@error line and the window's message)
std::string running_text(bool es);
// "This mod needs a newer version of the program: open MH4UHeavenfallPC.exe once ..." (--mount of a program too old)
std::string needs_newer_program_text(bool es);

// The names the game folder's mods/ sync (pc_files.cpp SyncMods) may delete or overwrite in load/mods: never Heavenfall's own
// mod (the one this program makes), nor a hidden name
bool sync_may_touch(const std::string& name);

// log.txt for this start: the last two kept as log_prev.txt and log_prev2.txt, a new log.txt (returns "w", to open it); or,
// for the program started by its own update (append), the old process's log.txt kept to be written on (returns "a")
const wchar_t* log_rotate(const std::string& home, bool append);
// stderr into that log.txt, unbuffered, and descriptor 2 with it (a crash's report, fault.cpp's and pc_crash.cpp's, is
// written there: no stdio in a program that is stopping). log_rotate's mode; nullptr: the log could not be opened
const wchar_t* log_open(const std::string& home, bool append);

// ---- the game's region: the game folder's game says it (its title), and the mod's sets and installed.json follow it
//   "usa"  the American game, 0004000000126300, with its 1.1 update (1.3.0 inside, 0004000E00126300)
//   "eur"  the European game, 0004000000126100, with its 1.1 update (1.1.0, 0004000E00126100)
inline constexpr const char* kUsa = "usa";
inline constexpr const char* kEur = "eur";
// The region of a game's or an update's title (the program id); "" for any other title (MH4G, MH XX, another game)
std::string region_of_title(uint64_t title_id);
bool region_known(const std::string& region);
// The region's save title folder (00126300, 00126100) and extdata folder (00001263, 00001261)
std::string region_save_title(const std::string& region);
std::string region_extdata(const std::string& region);
// The order a mod's folders are looked in for its files, the lowest first (Regions.modFolderRank): the title folder of
// the game of `region`, its update's, the other region's two, a folder that is no title, another game's title
int mod_folder_rank(const std::string& name, const std::string& region);

// ---- the editions table (Editions.java): the app's editions.json, bundled in the program (pc.cmake makes a header of it)
struct Edition {
    std::string id, name, repository, title, update_title, shared_file, release_file;  // shared_file "" none
    // (title and update_title are the American game's, for the apps released before the European one was played; titles has
    // each region's: region, {title, update_title})
    std::vector<std::pair<std::string, std::pair<std::string, std::string>>> titles;
    std::vector<std::pair<std::string, std::string>> sets;  // key (usa, usa_xx.HUD80, eur, eur_xx.HUD80, usa_4g, eur_xx_4g.HUD80...), file
    // The file of a set key ("" when the edition has none)
    std::string set(const std::string& key) const;
    // The file of the region's set, with MH XX or not, of a variant ("" its default set). With MH4G's exclusives it is a
    // difference over the region's default set (with MH XX or not) that holds the variant too
    std::string set_name(const std::string& region, bool xx, const std::string& variant = "", bool mh4g = false) const;
    // Whether it publishes sets with MH4G's exclusives: without them the program never asks for that game's file
    bool offers_mh4g() const;
    // Every file a release of this edition may carry: the sets, then the shared file
    std::vector<std::string> wanted_names() const;
};
struct Editions {
    std::string app_repository, app_apk, app_release_file;
    std::vector<Edition> list;
    const Edition* by_id(const std::string& id) const;
};
// The table in `json`; false with the reason when it is not one (the same checks as Editions.parse)
bool editions_parse(const std::string& json, Editions* out, std::string* error);
// The bundled table (the edition is its first: Heavenfall Beta)
const Editions& editions();

// ---- variants (Variants.java): "" the default set, HUD90..HUD50, TwoScreens
std::string variant_set_key(const std::string& region, bool xx, const std::string& variant, bool mh4g = false);
bool variant_known(const std::string& variant);
// The variant applied: the one wanted when the release carries its set, else the default
std::string variant_effective(const std::string& wanted, bool carried);
// The options that ask for `variant` (Single Screen and the HUD size; the rest kept)
hfopt::Options options_for_variant(hfopt::Options options, const std::string& variant);

// ---- installed.json (Installed.java, format 2)
struct LibraryFile {
    std::string sha256;
    int64_t size = 0;
    int64_t modified_ms = 0;
};
struct Installed {
    std::string edition, mod_version, set_name, set_sha256;
    bool xx = false;
    bool mh4g = false;  // made with MH4G's exclusives (a record without the key: no)
    std::string code_sha256, mod_code_sha256;
    std::string library_id, library_code_sha256;  // "" while no library was built
    bool has_library = false;                      // library_file is the built one's
    LibraryFile library_file;
    std::string library_key;   // a hint, "" when not known
    int64_t full_build_s = 0;  // a hint, 0 when none
    std::string variant;       // "" the default set's
    // The game's region the mod was made for, always written (last); a record without one is the American game's (every one
    // written before the European game was played), one naming another region is not read
    std::string region = kUsa;
    // The record in Installed.toJson's form: the same keys in the same order, compact, '/' written \/ (org.json)
    std::string to_json() const;
    // The record after a new mod was applied (the library's record kept: library_state finds it stale when the code
    // changed); a first install's has no library
    Installed applied(const std::string& version, const std::string& set, const std::string& set_sha, bool with_xx,
                      const std::string& code, const std::string& mod_code, const std::string& variant_name) const;
    static Installed fresh(const std::string& edition, const std::string& version, const std::string& set,
                           const std::string& set_sha, bool with_xx, const std::string& code, const std::string& mod_code,
                           const std::string& variant_name);
    Installed with_library(const std::string& id, const std::string& built_from, const LibraryFile& file) const;
    // The record with no library (a change of region: the library was built from the other region's game)
    Installed without_library() const;
};
constexpr int kInstalledFormat = 2;
// The record's rules (Installed's constructor): "" when it keeps them, else why not. Hashes are lower-cased on the way.
std::string installed_check(Installed* in);
// The record in `json`; false with the reason when it is not one (tryParse: nothing installed)
bool installed_parse(const std::string& json, Installed* out, std::string* error = nullptr);

// The code library's state for the installed mod (HomeModel.Library)
enum class Library { none, unknown, other_tools, other_mod, good };
const char* library_name(Library state);
// `in` null: no record. present: the library is in the game folder; on_disk_id: its id ("" none); wanted_id: the one
// this program runs with; file_matches: it is the file the record names (library_matches)
// `mod_code_now` (none: not checked): the digest of the mod's code on the disk now ("" when it cannot be read); the library
// is for that mod only when the record's library code is the same, whatever the record says of the mod
Library library_state(const Installed* in, bool present, const std::string& on_disk_id, const std::string& wanted_id,
                      bool file_matches, const std::string* mod_code_now = nullptr);
bool library_file_of(const std::string& path, LibraryFile* out);
// The size and time match (no hash read), or the size and the SHA-256 do
bool library_matches(const LibraryFile& file, const std::string& path);

// ---- the update's plan (UpdatePlan.java, without the app's own steps: the program's update is pc_updates.cpp's)
enum class Step { set, variant, shared, apply };
enum class Refusal { none, bad_tag, older, options, no_release, no_set, no_shared };
const char* step_name(Step step);  // the @@stage word: set, variant, shared, apply
const char* refusal_name(Refusal refusal);
struct PlanInput {
    const Installed* installed = nullptr;  // null: nothing installed
    bool has_release = false;               // the release is known (latest_mod its tag)
    std::string latest_mod;
    const pcrel::Asset* set_asset = nullptr;
    const pcrel::Asset* variant_asset = nullptr;
    const pcrel::Asset* shared_asset = nullptr;
    bool xx = false;               // the sets with MH XX (the player gave MH XX and the release has them)
    bool mh4g = false;             // variant_asset is the one with MH4G's exclusives (the same, of MH4G)
    bool set_names_shared = false; // the edition names a shared file
    std::string variant;           // the variant the options ask for
    bool force_mod = false;        // made again whatever the record says (--mount, a mod not the one recorded)
};
struct PlanStep {
    Step kind;
    pcrel::Asset asset;  // the file of a download
    int64_t weight_ms;
};
struct Plan {
    enum Status { up_to_date, steps, refused } status = up_to_date;
    Refusal refusal = Refusal::none;
    std::vector<PlanStep> list;
    std::string mod_target;  // the release's tag
    bool xx = false, mh4g = false;
    std::string variant;     // the variant applied
    bool has(Step kind) const;
    // How far the update is, 0..1000, in step `index` at `fraction` of it (by the steps' weights)
    int permille(size_t index, double fraction) const;
};
// The bar's weights, the Android app's tuning.json's (download_kib_s, apply_kib_s)
constexpr int64_t kDownloadKibPerSecond = 3000, kApplyKibPerSecond = 25000;
Plan plan_make(const PlanInput& in);

// ---- the mod's code (ModCode.java): the digest of the files outside romfs/ and of romfs/packs/ (mod_settings_rows.json
// at the top left out); false when the folder has no exefs/code.bin or a file can't be read
bool mod_code_digest(const std::string& mod_dir, std::string* hex);

// ---- the swap (ModSwap.java): the mod made in `staging`, put in place by renames in one folder
struct Swap {
    std::string installed, staging, old;
};
enum class Recovery { nothing, old_restored, old_removed };
// A swap cut short put right: the old mod back when the new one is not in place, else the old one deleted
bool swap_recover(const Swap& s, Recovery* what = nullptr);
bool swap_begin(const Swap& s);  // recover, then an empty staging folder
bool swap_commit(const Swap& s); // the old mod aside, the new one in place, the old one deleted (put back on a failure)
void swap_discard(const Swap& s);

// ---- the save's copy before an update (UpdateBackups.java): <dir>/<yyyy-MM-dd_HH-mm-ss>_mod-<v>_app-<v> with the
// marker, latest.txt naming it, the copy before it deleted (only one with an intact marker). The save: each title's data,
// its metadata and its extdata in `save_root` (sdmc/), as SaveFolder.copySaveInto. Returns the folder made, "" when there
// was no save (nothing to copy) or it failed (`error` says why)
std::string backup_make(const std::string& dir, const std::string& save_root, const std::string& mod_version,
                        const std::string& app_version, int64_t time_ms, std::string* error);
std::string backup_expected(const std::string& dir);  // the folder latest.txt names, when its marker is intact
std::string backup_clean(const std::string& version);

// ---- the save when the game's region changes (the European batch's rule; Android's Java does the same steps). `from`: the
// region installed.json names, `to`: the game folder's. A save "with hunters" has a user1, user2 or user3 with bytes.
//   1. `to` has no save with hunters and `from` has one: both regions' save folders and extdata folders (whatever is there)
//      are copied first into <region_backups>/<yyyy-MM-dd_HH-mm-ss>/, under their own paths in the SD card's
//      Nintendo 3DS/<id0>/<id1>/ folder (title/00040000/<00126300|00126100>/data/..., extdata/00000000/<00001263|00001261>/...);
//      then `from`'s save folder (data/00000001, its .metadata with it) and its extdata take `to`'s places (what was in those
//      places is in the copy). Moved.
//   2. Both have a save with hunters: nothing moves. Both kept.
//   3. `from` has none (or the regions are the same, or one is not a region): nothing.
// No save file's bytes change (the two regions' saves are of one format: Heavenfall's B502), and no other title is touched.
// A move cut short is put back (what was set aside returns); the copy stays either way.
// failed: not moved, everything put back; failed_split: not moved and not everything could be put back (the copy has both)
enum class SaveMove { nothing, moved, both_kept, failed, failed_split };
struct SaveMoveResult {
    SaveMove what = SaveMove::nothing;
    std::string backup;  // the copy's folder ("" none made)
    std::string line;    // one line for the log
};
// The button of a task dialog (ids from 100), else Esc and the X: the last button, or none (-1) where closing is no answer.
int dialog_choice(int pressed, int buttons, bool closable);
bool save_has_hunters(const std::string& save_root, const std::string& region);
SaveMoveResult save_move_for_region(const std::string& save_root, const std::string& region_backups, const std::string& from,
                                    const std::string& to, int64_t time_ms);
// The player's notice ("" for nothing): moved ("Your save moved to the European game (a copy is in save_backups/region)."),
// both kept, or failed
std::string save_move_notice(SaveMove what, const std::string& to, bool es);

// ---- the flag files (HeavenfallFlags.java): 16 bytes each into the extdata user/ folders that are there
std::array<uint8_t, 16> cheat_bytes(bool allowed);
std::array<uint8_t, 16> option_bytes(const hfopt::Options& o);
// The folders written. `seed_id` (the running game's extdata id, "00001263"): an extdata that is not there yet (a new port's
// first start: the game makes its user/ folder during its first boot, after this call) gets the files in its hf_seed/ folder
// instead, which the extdata service copies into user/ as the game makes it (mh4n/native/src/services/fs/extdata_seed.h), so
// the first session reads the installer's choices, not the Beta's defaults. "": only the folders that are there
int write_flags(const std::string& save_root, const hfopt::Options& o, const std::string& seed_id = "");
// The extdata folder's name of a title (0004000000126300 -> "00001263"), "" for 0
std::string extdata_id_of_title(unsigned long long title);

// ---- the places (above)
struct Places {
    std::string home, dir, mods, mod, staging, old, save_root, backups, region_backups;
    std::string installed_file() const { return dir + "/installed.json"; }
    std::string options_file() const { return dir + "/" + hfopt::kFile; }
    std::string xx_file() const { return dir + "/xx_path.txt"; }
    std::string mh4g_file() const { return dir + "/mh4g_path.txt"; }
    std::string downloads() const { return dir + "/downloads"; }
    // The save's move for a change of region, kept for the window's next start to tell (--mount has no window): one line,
    // "<moved|both_kept|failed> <region>"
    std::string region_notice_file() const { return dir + "/region_notice.txt"; }
    Swap swap() const { return Swap{mod, staging, old}; }
};
// `user`: the program's user folder (mods in its load/mods); `save_root`: the folder with sdmc/; `save_backups`: the
// program's save_backups (the update's copies in its update/, a change of region's in its region/)
Places places_of(const std::string& home, const std::string& user, const std::string& save_root,
                 const std::string& save_backups);
// heavenfall_options.h's files there (hfopt::files_dir, hfopt::installed_dir) and the folder made
void use_places(const Places& p);
std::string xx_path(const Places& p);
bool set_xx_path(const Places& p, const std::string& path);  // "" forgets it
// The same for the Heavenfall folder `dir` alone (the settings panel's, which has no Places)
std::string xx_path_in(const std::string& dir);
bool set_xx_path_in(const std::string& dir, const std::string& path);
// The same of Monster Hunter 4G (mh4g_path.txt)
std::string mh4g_path_in(const std::string& dir);
bool set_mh4g_path_in(const std::string& dir, const std::string& path);
// The mod on in load_order.txt ("# off: Heavenfall" taken out; a mod the file does not name is on)
bool keep_mod_on(const std::string& mods_dir);
bool read_installed(const Places& p, Installed* out);
bool write_installed(const Places& p, const Installed& in);
// The notice a change of region left (save_move_notice's, in the player's language), the file then deleted; "" none
std::string take_region_notice(const Places& p, bool es);
// The region of the mod installed.json in the Heavenfall folder `dir` records ("" nothing installed)
std::string installed_region_in(const std::string& dir);

// ---- the update (UpdateRunner.java)
// What a run says as it goes: a step's word (@@stage) and its line in the player's language, the bar (0..1000), the log
class Report {
public:
    virtual ~Report() = default;
    virtual void stage(const char* word, const std::string& line) { (void)word, (void)line; }
    virtual void progress(int permille) { (void)permille; }
    virtual void log(const std::string& line) { (void)line; }
};
// The game folder's code library, as pc_look_at_folder found it
struct LibraryOnDisk {
    std::string path;    // "" none
    std::string id;      // its id ("" none)
    std::string wanted;  // the id this program runs with (pcb_wanted_id)
};
struct Request {
    Places places;
    const Edition* edition = nullptr;  // null: the bundled table's first
    std::string base, update, xx, mh4g;  // the game, its update, MH XX and MH4G ("" none)
    std::string region;                // the game's (kUsa, kEur; "" the American): its sets. Another region than the one
                                       // installed.json names makes the mod again and moves the save (save_move_for_region)
    std::string variant;               // the variant the options ask for
    bool force_mod = false;
    bool xx_required = false;          // MH XX was asked for (--mount --xx): a release without sets with it is a failure
    bool mh4g_required = false;        // the same of MH4G (--mount --mh4g)
    bool es = false;
    std::string app_version;           // (the save copy's name)
};
enum class Result { up_to_date, updated, failed, cancelled };
const char* result_name(Result r);
struct Outcome {
    Result result = Result::failed;
    bool offline = false;     // the release could not be had (no network, GitHub refused): what is installed plays
    std::string error;        // the player's line ("" when it did not fail)
    std::string detail;       // the log's
    bool installed = false;   // a mod is in place with its record (after this)
    // installed, but for the other region's game (its mod could not be made again for the game folder's): it must not play
    bool wrong_region = false;
    std::string installed_region;  // the region of the mod in place ("" none)
    bool needs_newer = false; // failed: the set is of a format newer than this program reads
    // A line for the player that is not a failure (the update went on): MH XX was given and is not there any more, so the
    // mod is made without it (or left as it is) until it is chosen again
    std::string note;
};
Outcome update(const Request& request, Report& report, const std::atomic<bool>* cancel = nullptr);
// The library's state for what is installed now
Library library_now(const Places& p, const LibraryOnDisk& lib);
// After the code library was built (by the installed mod's code, as it is in the mod's folder now): its record in
// installed.json. False with the reason when nothing is installed or the library is not there.
bool record_library(const Places& p, const LibraryOnDisk& lib, std::string* error);

// ---- the applier's codes in words (ApplyError.java)
std::string apply_failure(int code, int stage, bool es);

// ---- --mount (no window): `--mount --game-folder <dir> [--variant <v>] [--xx <MH XX .3ds>] [--mh4g <MH4G .3ds>]`
struct MountArgs {
    std::string game_folder, xx, mh4g;
    bool has_variant = false, has_xx = false, has_mh4g = false;
    std::string variant;
};
// The arguments after the program's name; false with the reason when they are wrong (exit code 2)
bool mount_args(const std::vector<std::string>& args, MountArgs* out, std::string* error);
// The lines the contract names on `out`: @@stage <word>, @@progress <0-100>, @@error <line>; the log into `log` (may be
// null) and stderr
class LineReport : public Report {
public:
    LineReport(std::FILE* out, std::FILE* log) : out_(out), log_(log) {}
    void stage(const char* word, const std::string& line) override;
    void progress(int permille) override;
    void log(const std::string& line) override;
    void error(const std::string& line);
private:
    std::FILE* out_;
    std::FILE* log_;
    int last_percent_ = -1;
};
// The mount: the variant (asked, else the options'), the MH XX path kept (or forgotten), the options set to the
// variant, then update() with the mod made again. `base`/`update`: the game folder's game and update ("" when the
// folder lacks one: an error), `region` their region (Request::region). Everything is checked before anything is changed
// (the options, xx_path.txt). It holds the run lock (waiting `lock_wait_ms` for it). Exit code: 0 done, 1 failed,
// kExitRunning (3) the program is running.
int mount(const MountArgs& args, const Places& p, const std::string& base, const std::string& update, const std::string& region,
          bool es, const std::string& app_version, LineReport& report, int lock_wait_ms = 3000);

}  // namespace hfhome

// ---- the start screen (pc_launcher.cpp): the start's work with no button, a line and a bar in a window of its own
struct PcStartView {
    std::string line;       // what is going on, in the player's language
    int permille = -1;      // the bar, 0..1000 (-1: none yet)
    bool building = false;  // the code library is being built: the line and the bar are the builder's (pcb_snapshot)
    std::string note;       // a failure said under the line (the game goes on after it)
};
// `step` is called every frame on the main thread and fills the view; the screen ends when it returns true. The window
// shows only when the work takes longer than a moment. Closing it calls `cancel` once and waits for `step` to end: false
// then (the program ends).
bool pc_start_screen(bool es, const std::function<bool(PcStartView*)>& step, const std::function<void()>& cancel);
