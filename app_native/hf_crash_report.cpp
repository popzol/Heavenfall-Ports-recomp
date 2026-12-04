// Heavenfall (1.1.2): the app's own part of the report at a stop (hf_crash_report.h). Runs inside a signal handler (a bad
// guest access's, or crash_screen.cpp's own): only open/read/close/write, clock_gettime, fixed buffers on the stack.
#include "hf_crash_report.h"

#include <fcntl.h>
#include <unistd.h>

#include <cstdint>

#include "diag.h"
#include "hf_crash_text.h"
#include "hooks.h"
#include "mh4n/memory.h"

extern "C" volatile uint64_t g_present_count;  // (android_main.cpp: the game's frames shown)

namespace {

using Write = void (*)(const char* text, std::size_t n);

constexpr std::size_t kPath = 512;
char g_files[2][kPath];  // mh4u-app.ini, mh4u.ini

void Copy(char* to, std::size_t capacity, const char* from) {
    std::size_t n = 0;
    for (; from != nullptr && from[n] != '\0' && n + 1 < capacity; ++n) to[n] = from[n];
    to[n] = '\0';
}

// The first `capacity - 1` bytes of the file at `path`, 0-terminated; how many (-1: not readable).
long ReadHead(const char* path, char* out, std::size_t capacity) {
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    std::size_t n = 0;
    while (n + 1 < capacity) {
        const ssize_t r = read(fd, out + n, capacity - 1 - n);
        if (r <= 0) break;
        n += static_cast<std::size_t>(r);
    }
    close(fd);
    out[n] = '\0';
    return static_cast<long>(n);
}

// The file's lines (its newlines; /proc/self/maps: the map entries); -1: not readable.
long long CountLines(const char* path) {
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    char chunk[2048];
    long long lines = 0;
    for (;;) {
        const ssize_t r = read(fd, chunk, sizeof chunk);
        if (r <= 0) break;
        for (ssize_t i = 0; i < r; ++i) lines += chunk[i] == '\n' ? 1 : 0;
    }
    close(fd);
    return lines;
}

void Mb(hfcrash::Text& t, long long kb) {
    if (kb < 0) {
        t.Str("?");
    } else {
        t.Dec(kb / 1024);
    }
    t.Str(" MB");
}

void Line(Write write, const hfcrash::Text& t) {
    write(t.data(), t.size());
    write("\n", 1);  // (even after a line cut at its buffer's end)
}

// Where the game was: the hooks' last state (Port::Hooks::FactsAtStop) and its mode and quest's number, read now.
void Game(Write write) {
    using State = Port::Hooks::GameState;
    const Port::Hooks::StopFacts facts = Port::Hooks::FactsAtStop(&mh4n::fault::ReadGuest);
    const State& s = facts.state;
    char buffer[512];
    hfcrash::Text t(buffer, sizeof buffer - 1);
    t.Str("    the game: ");
    switch (s.place) {
    case State::PLACE_OTHER: t.Str("another place (the title, the character's creation or the Arena's equipment)"); break;
    case State::PLACE_TOWN: t.Str("a town"); break;
    case State::PLACE_QUEST: t.Str("a quest"); break;
    default: t.Str("the place not known"); break;
    }
    if (s.front_end == 1) t.Str(", the intro, the title or a save's choice");
    t.Str(s.menu == 1 ? ", a menu or a talk has the buttons" : s.menu == 0 ? ", the hunter is played" : "");
    if (s.place == State::PLACE_TOWN && s.town_panel >= 0) {
        t.Str(", the touch screen's page ");
        t.Dec(s.town_panel);
    }
    if (s.place == State::PLACE_QUEST && s.weapon >= 0) {
        t.Str(", weapon class ");
        t.Dec(s.weapon);
        t.Str(s.weapon_drawn == 1 ? " drawn" : s.weapon_drawn == 0 ? " sheathed" : "");
        if (s.action >= 0) {
            t.Str(", the hunter's action ");
            t.Hex(static_cast<std::uint64_t>(s.action), 4);
        }
    }
    t.Str("; the game's frame ");
    t.Dec(s.frame);
    t.Str(", its mode ");
    if (facts.mode < 0) {
        t.Str("not read");
    } else {
        t.Dec(facts.mode);
        t.Str(facts.mode == 1   ? " (a quest)"
              : facts.mode == 2 ? " (a town)"
              : facts.mode == 3 ? " (the Arena's equipment)"
                                : "");
    }
    if (facts.quest > 0) {
        t.Str(", quest number ");
        t.Dec(facts.quest);
    }
    t.Str("; frames shown ");
    t.Dec(static_cast<long long>(g_present_count));
    Line(write, t);
}

// The process's memory and the phone's, from /proc now.
void Memory(Write write) {
    char status[4096];
    const long status_n = ReadHead("/proc/self/status", status, sizeof status);
    char meminfo[2048];
    const long meminfo_n = ReadHead("/proc/meminfo", meminfo, sizeof meminfo);
    const std::size_t sn = status_n > 0 ? static_cast<std::size_t>(status_n) : 0;
    const std::size_t mn = meminfo_n > 0 ? static_cast<std::size_t>(meminfo_n) : 0;
    char buffer[512];
    hfcrash::Text t(buffer, sizeof buffer - 1);
    t.Str("    memory: resident ");
    Mb(t, hfcrash::ProcNumber(status, sn, "VmRSS:"));
    t.Str(" (the most ");
    Mb(t, hfcrash::ProcNumber(status, sn, "VmHWM:"));
    t.Str("), virtual ");
    Mb(t, hfcrash::ProcNumber(status, sn, "VmSize:"));
    t.Str(", swapped out ");
    Mb(t, hfcrash::ProcNumber(status, sn, "VmSwap:"));
    t.Str(", ");
    t.Dec(hfcrash::ProcNumber(status, sn, "Threads:"));
    t.Str(" threads, ");
    t.Dec(CountLines("/proc/self/maps"));
    t.Str(" map entries; the phone: ");
    Mb(t, hfcrash::ProcNumber(meminfo, mn, "MemAvailable:"));
    t.Str(" available of ");
    Mb(t, hfcrash::ProcNumber(meminfo, mn, "MemTotal:"));
    t.Str(", swap ");
    Mb(t, hfcrash::ProcNumber(meminfo, mn, "SwapFree:"));
    t.Str(" free of ");
    Mb(t, hfcrash::ProcNumber(meminfo, mn, "SwapTotal:"));
    Line(write, t);
}

// The options in use: the two files as they are now (as saved; the settings panel saves on each change).
void Options(Write write) {
    static const char* const kTitles[2] = {"mh4u-app.ini (the app's options)", "mh4u.ini (the port's game options)"};
    for (int i = 0; i < 2; ++i) {
        if (g_files[i][0] == '\0') continue;
        const int fd = open(g_files[i], O_RDONLY | O_CLOEXEC);
        if (fd < 0) {
            char buffer[160];
            hfcrash::Text t(buffer, sizeof buffer - 1);
            t.Str("    ");
            t.Str(kTitles[i]);
            t.Str(": no file");
            Line(write, t);
            continue;
        }
        hfcrash::IniLines lines(kTitles[i], write);
        char chunk[1024];
        long total = 0;
        for (ssize_t r; total < (64 << 10) && (r = read(fd, chunk, sizeof chunk)) > 0; total += r) {
            lines.Feed(chunk, static_cast<std::size_t>(r));
        }
        close(fd);
        lines.Finish();
    }
}

}  // namespace

void hf_crash_report_files(const char* app_ini, const char* game_ini) {
    Copy(g_files[0], kPath, app_ini);
    Copy(g_files[1], kPath, game_ini);
}

void hf_crash_report_app(void*, void (*write)(const char* text, std::size_t n)) {
    char buffer[160];
    hfcrash::Text t(buffer, sizeof buffer - 1);
    const std::uint64_t s = diag_session_seconds();
    t.Str("*** MH4U: the app at the stop, ");
    t.Dec(static_cast<long long>(s / 3600));
    t.Put(':');
    t.Put(static_cast<char>('0' + s / 60 % 60 / 10));
    t.Put(static_cast<char>('0' + s / 60 % 10));
    t.Put(':');
    t.Put(static_cast<char>('0' + s % 60 / 10));
    t.Put(static_cast<char>('0' + s % 10));
    t.Str(" into the session:");
    Line(write, t);
    Game(write);
    Memory(write);
    Options(write);
}
