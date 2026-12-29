// Mod Settings in the app, the game's side (heavenfall_modset.h): with Heavenfall's code mod on and its rows file read,
// at each of the game's frames the app reads the mailbox (the variable mod_mailbox of the mod's code, at the address the
// rows file gives), keeps what it shows for the settings panel, writes the app's requests into it when they are not
// there whole, and keeps hfmodset (the last character played) beside the save from it. The app never writes the save:
// the mod's code applies the requests to the character's save zone (Heavenfall's mod_options.c mailbox_frame).
#include "heavenfall_modset.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>

#include "heavenfall_options.h"
#include "hooks.h"
#include "mh4n/registry.h"
#include "mh4n/runtime.h"
#include "yield_table.h"

namespace hfms {
namespace {

constexpr std::chrono::milliseconds kSnapshotEvery{2000};        // hfmodset written at most this often

std::mutex g_mutex;
Live g_live;              // the panel's copy
Requests g_asked;         // what the mailbox holds
bool g_on = false;        // the mod and its rows: the frames read the mailbox
std::atomic<bool> g_hire_menu{false};  // B235: Heavenfall's Hunters for Hire menu runs (the mailbox's `screens`)
std::atomic<int> g_wheel_enabled{-1};  // Radial Menu on for the character in play (1 on, 0 off, -1 unknown / no rows)
Rows g_rows;              // (its signature: a save made for other rows is not the mailbox's)
hfopt::Options g_switches;  // the app's switches as the game read them at its start (live_acting_place)

bool switch_on(const std::string& key) {
    return key == "cheats" ? g_switches.cheats : key == "quality_of_life" ? g_switches.quality_of_life
                                               : key == "layered_gear"   ? g_switches.layered_gear
                                                                         : false;
}
// heavenfall: the HUD editor's map piece (HUD Layout's minimap, the set's hud_request): what the game said at its last
// frame, and the request it has not seen yet with its serial
bool g_hud_on = false;      // the set has hud_request
bool g_hud_read = false;    // ... and the game has written its part
HudNow g_hud_now;
bool g_hud_pending = false;
HudAsk g_hud_want;
int g_hud_serial = 0;       // the app's last request (0: none yet)

// hfmodset's writer: off the game's thread (a file beside the save), the newest zone only
std::mutex g_write_mutex;
std::condition_variable g_write_wake;
std::array<uint8_t, kZone> g_to_write{};
bool g_write_pending = false;
bool g_writer_started = false;

void Writer() {
    for (;;) {
        std::array<uint8_t, kZone> zone;
        {
            std::unique_lock lock(g_write_mutex);
            g_write_wake.wait(lock, [] { return g_write_pending; });
            zone = g_to_write;
            g_write_pending = false;
        }
        const int n = write_snapshot(zone.data());
        std::fprintf(stderr, "[Info] App: Heavenfall's Mod Settings: the last character's choices kept (%d folder%s)\n", n,
                     n == 1 ? "" : "s");
    }
}

void WriteSnapshot(const std::array<uint8_t, kZone>& zone) {
    std::lock_guard lock(g_write_mutex);
    g_to_write = zone;
    g_write_pending = true;
    if (!g_writer_started) {
        g_writer_started = true;
        std::thread(Writer).detach();  // (lives as long as the app: a write a frame at most every 2 s)
    }
    g_write_wake.notify_one();
}

// The frames' own state (only the frame callback touches it)
struct Frames {
    mh4n::Runtime* runtime = nullptr;
    uint32_t address = 0;
    int size = kMailboxSizeV1;               // the set's mailbox (its rows file's version)
    int screens_at = -1, hire_bit = 0;       // its `screens` byte (B235; -1: none)
    uint32_t hud_view = 0;                   // B366: where HUD Layout reads what the app shows (0: the set has none)
    uint32_t hud_request = 0;                // the map piece's requests to HUD Layout's minimap (0: the set has none)
    int hud_minimap = 0, hud_exact = 0;      // (the minimap's number there, the bit of a move kept as asked)
    std::array<uint8_t, kMailboxSize> last{};
    bool last_read = false;
    std::array<uint8_t, kZone> written{};  // hfmodset's zone (read at start, then each one written)
    bool have_written = false;
    std::chrono::steady_clock::time_point written_at{};
};
Frames g_frames;

// Each new frame: on the scheduler's thread, at a safe point (no guest thread runs, though the mod's code may have
// stopped halfway through the mailbox: a copy is taken once two frames agree, and requests written halfway through its
// reading are all applied at the next frame, as its serial is read once)
void Frame(mh4n::u32, mh4n::u64) {
    Frames& f = g_frames;
    std::array<uint8_t, kMailboxSize> box{};
    std::array<uint8_t, kMailboxTable> want;
    {
        std::lock_guard lock(g_mutex);
        if (!g_on) return;
        want = mailbox_table(g_asked);
    }
    // B366: what the app shows of the top screen, for HUD Layout's editor: the picture shown and how the map is drawn
    // in it (written when the game's copy differs, a game restarted included)
    if (f.hud_view != 0) {
        const Port::Hooks::HudPicture p = Port::Hooks::CurrentHudPicture();
        const std::array<uint8_t, kHudViewSize> view =
            hud_view(p.left, p.right, p.map_dx, p.map_dy, p.map_scale, p.map_anchor[0], p.map_anchor[1]);
        std::array<uint8_t, kHudViewSize> held{};
        if (!f.runtime->Memory().ReadBlock(held.data(), f.hud_view, kHudViewSize) || held != view)
            f.runtime->Memory().WriteBlock(f.hud_view, view.data(), kHudViewSize);
    }
    // heavenfall: the HUD editor's map piece. What the game says HUD Layout's minimap has (its part of hud_request, after
    // its last frame), and the editor's request written while the game has not seen it (a newer one replaces it)
    if (f.hud_request != 0) {
        std::array<uint8_t, kHudRequestSize> held{};
        if (f.runtime->Memory().ReadBlock(held.data(), f.hud_request, kHudRequestSize)) {
            const HudNow now = hud_now(held.data() + kHudAskSize);
            std::array<uint8_t, kHudAskSize> ask{};
            bool write = false;
            {
                std::lock_guard lock(g_mutex);
                g_hud_now = now, g_hud_read = true;
                if (g_hud_pending && now.applied == g_hud_serial) g_hud_pending = false;
                if (g_hud_pending) {
                    ask = hud_ask_bytes(g_hud_serial, f.hud_minimap, f.hud_exact, g_hud_want);
                    write = std::memcmp(held.data(), ask.data(), kHudAskSize) != 0;
                }
            }
            if (write) f.runtime->Memory().WriteBlock(f.hud_request, ask.data(), kHudAskSize);
            if (!write && held[kHudWideAt] != 1) {  // (B900: the menus may go to the sides of the picture)
                const uint8_t wide = 1;
                f.runtime->Memory().WriteBlock(f.hud_request + kHudWideAt, &wide, 1);
            }
        }
    }
    if (!f.runtime->Memory().ReadBlock(box.data(), f.address, static_cast<size_t>(f.size))) return;
    if (get32(box.data()) != kMailboxMagic || box[4] != kMailboxVersion) {
        f.last_read = false;  // (the mod's frame has not run yet, or the memory there is not the mailbox)
        g_hire_menu.store(false);
        g_wheel_enabled.store(-1, std::memory_order_relaxed);
        return;
    }
    // B235: the mod's screens the town counts as a menu (one byte, the game's last frame: no second read needed)
    g_hire_menu.store(f.screens_at >= 0 && (box[f.screens_at] & f.hire_bit) != 0);
    // the app's requests: written whole when the mailbox does not hold them (a save of the page, the first frames)
    if (std::memcmp(box.data() + kMailboxAskedAt, want.data(), kMailboxTable) != 0)
        f.runtime->Memory().WriteBlock(f.address + kMailboxAskedAt, want.data(), kMailboxTable);
    const bool same = f.last_read && same_game_part(f.last.data(), box.data());
    f.last = box, f.last_read = true;
    if (!same) return;
    Live live;
    live.running = true;
    live.character = box[5] == 1;
    std::memcpy(live.zone.data(), box.data() + kMailboxZoneAt, kZone);
    int wheel_on = 0;
    {
        std::lock_guard lock(g_mutex);
        g_live = live;
        if (live.character && box[kMailboxWheelAt] == 1)
            wheel_on = wheel_place(g_rows, "enabled", live.zone.data(), switch_on) == 1 ? 1 : 0;
    }
    g_wheel_enabled.store(wheel_on, std::memory_order_relaxed);
    // hfmodset: the character's choices once they play (a town or a quest; not the title or the creation), a zone not
    // the mod's too (a character who chose nothing: the page shows the mod's own values)
    if (!live.character || (f.have_written && f.written == live.zone)) return;
    const int place = Port::Hooks::CurrentGameState().place;
    if (place != Port::Hooks::GameState::PLACE_TOWN && place != Port::Hooks::GameState::PLACE_QUEST) return;
    const auto now = std::chrono::steady_clock::now();
    if (f.have_written && now - f.written_at < kSnapshotEvery) return;
    f.written = live.zone, f.have_written = true, f.written_at = now;
    WriteSnapshot(live.zone);
}

void Start(mh4n::Runtime& rt) {
    g_wheel_enabled.store(-1, std::memory_order_relaxed);
    if (!Port::Yield::On()) return;  // (Heavenfall's code mod is off: no mailbox in the game)
    const std::string path = rows_path();
    Rows rows = path.empty() ? Rows() : read_rows(path);
    if (!rows.ok) {
        std::fprintf(stderr, "[Info] App: Heavenfall's Mod Settings: not in the app (%s)\n",
                     path.empty() ? "no mod folder" : rows.error.c_str());
        return;
    }
    const Requests asked = read_requests(rows.signature);
    g_frames.runtime = &rt;
    g_frames.address = rows.mailbox;
    g_frames.size = rows.mailbox_size;
    g_frames.screens_at = rows.screens_at, g_frames.hire_bit = rows.hire_menu_bit;
    g_frames.hud_view = rows.hud_view;
    g_frames.hud_request = rows.hud_request;
    g_frames.hud_minimap = rows.hud_minimap, g_frames.hud_exact = rows.hud_exact;
    g_frames.have_written = read_snapshot(g_frames.written.data());
    std::fprintf(stderr, "[Info] App: Heavenfall's Mod Settings: the mailbox at 0x%08x, requests up to %d\n",
                 static_cast<unsigned>(rows.mailbox), asked.serial);
    {
        std::lock_guard lock(g_mutex);
        g_rows = std::move(rows);
        g_asked = asked;
        g_switches = hfopt::read(hfopt::options_path());
        g_hud_on = g_frames.hud_request != 0;
        g_on = true;
    }
    rt.OnFrame(Frame);
}
MH4N_REGISTER(mh4n::BootStep, "zz.android.heavenfall_modset", mh4n::BootStep{mh4n::Phase::Started, Start});

}  // namespace

Live live_snapshot() {
    std::lock_guard lock(g_mutex);
    return g_on ? g_live : Live();
}

void live_set(const Requests& q) {
    std::lock_guard lock(g_mutex);
    if (g_on && q.signature == g_rows.signature) g_asked = q;
}

bool live_hire_menu() { return g_hire_menu.load(); }

HudLayout live_hud_layout() {
    std::lock_guard lock(g_mutex);
    HudLayout l;
    if (!g_on || !g_hud_on || !g_hud_read) return l;
    l.on = true, l.now = g_hud_now, l.pending = g_hud_pending, l.want = g_hud_want;
    return l;
}

bool live_hud_ask(const HudAsk& want) {
    std::lock_guard lock(g_mutex);
    if (!g_on || !g_hud_on) return false;
    g_hud_serial = hud_next_serial(g_hud_serial, g_hud_now.applied);
    g_hud_want = want, g_hud_pending = true;
    return true;
}

int live_acting_place(const std::string& id) {
    std::lock_guard lock(g_mutex);
    if (!g_on || !g_live.character) return -1;
    return acting_place(g_rows, id, g_live.zone.data(), switch_on);
}

int live_wheel_enabled() { return g_wheel_enabled.load(std::memory_order_relaxed); }

}  // namespace hfms
