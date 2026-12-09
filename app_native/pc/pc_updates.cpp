// Heavenfall for PC: the program's own update at the start (pc_app.h pc_self_update), the glue of pc_selfupdate.h with the
// window's start: the folder and the version, the Check for updates switch ([Interface] Updates), the log, and the program
// started again once its files are the new version's. This replaces upstream's notice, which only opened its page.
//
// Never during a game: it is called once, at the start, before the mod's update and before anything of the game.
// Offline, or any failure: it goes on with the program as it is, and the log says why.
//
// Tests (test builds, CMake's MH4UHF_TEST_HOOKS): MH4UHF_TEST_API=<http://127.0.0.1:port> is a local test release
// (pc_release.h); MH4UHF_NO_SELF_UPDATE=1 skips the update; MH4U_TEST_PIDS=<file> gets the started program's process id.
// Release builds read none of the three.

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include "app_settings.h"
#include "app_version.h"
#include "pc_app.h"
#include "pc_selfupdate.h"

#include <windows.h>  // (last: its macros)

namespace {

void Log(const std::string& line) { std::fprintf(stderr, "[updates] %s\n", line.c_str()); }

#ifdef MH4UHF_TEST_HOOKS
std::string Env(const char* name) {
    char v[1024];
    const DWORD n = GetEnvironmentVariableA(name, v, sizeof v);
    return n > 0 && n < sizeof v ? std::string(v, n) : std::string();
}
#endif

// The program started again with the arguments this one had (a new process: the runtime runs once in one)
bool StartAgain(const std::string& exe_dir, const std::string& exe_name) {
    std::wstring line = GetCommandLineW();
    size_t rest = 0;  // (what follows the program's own name)
    if (!line.empty() && line[0] == L'"') {
        const size_t close = line.find(L'"', 1);
        rest = close == std::wstring::npos ? line.size() : close + 1;
    } else {
        const size_t space = line.find(L' ');
        rest = space == std::wstring::npos ? line.size() : space;
    }
    const auto wide = [](const std::string& u8) {
        const int n = MultiByteToWideChar(CP_UTF8, 0, u8.data(), static_cast<int>(u8.size()), nullptr, 0);
        std::wstring w(static_cast<size_t>(n), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, u8.data(), static_cast<int>(u8.size()), w.data(), n);
        return w;
    };
    const std::wstring exe = wide(exe_dir) + L"\\" + wide(exe_name);
    // (the new process goes on in the log this one has written: pc_main.cpp's OpenLog appends when it is told)
    SetEnvironmentVariableA(kLogAppend, "1");
    std::wstring cmd = L"\"" + exe + L"\"" + line.substr(rest);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, wide(exe_dir).c_str(), &si, &pi)) {
        Log("could not start the new version (error " + std::to_string(GetLastError()) + ")");
        return false;
    }
#ifdef MH4UHF_TEST_HOOKS
    if (const std::string pids = Env("MH4U_TEST_PIDS"); !pids.empty()) {  // (a test: the runner waits for it too)
        std::ofstream out(pids, std::ios::app);
        out << pi.dwProcessId << "\n";
    }
#endif
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    Log("the new version is started (pid " + std::to_string(pi.dwProcessId) + ")");
    return true;
}

}  // namespace

bool pc_self_update(bool spanish, const PcStartProgress& progress, const std::atomic<bool>* cancel) {
    pcself::Config c;
    c.dir = pc_paths().exe_dir;
    c.cancel = cancel;
    c.current_version = MH4U_APP_VERSION;
    c.spanish = spanish;
    c.log = Log;
    c.progress = progress;
    // an interrupted update undone and the leftovers deleted, before anything else (also with the update switched off)
    const bool exe_back = pcself::recover(c);
    if (exe_back) {
        if (cancel != nullptr && cancel->load()) return false;  // (the screen was closed: the program ends, to be started by the player)
        Log("the program's own file was put back: starting it again");
        if (StartAgain(c.dir, c.exe_name)) return true;
    }
    if (!app_setting_bool("Interface", "Updates", true)) return false;  // (Check for updates, off)
#ifdef MH4UHF_TEST_HOOKS
    if (!Env("MH4UHF_NO_SELF_UPDATE").empty()) return false;
#endif
    const pcself::Result result = pcself::update(c);
    switch (result.kind) {
    case pcself::Kind::updated:
        if (!result.restart) {  // (the start screen was closed during the update: finished, but not started again)
            Log("the start screen was closed: the new version runs at the next start");
            return false;
        }
        if (progress) progress(pcself::text_restarting(spanish), 100);
        return StartAgain(c.dir, c.exe_name);  // (false: the new files are in; they run at the next start)
    case pcself::Kind::skipped: Log("no update: " + result.why); break;
    case pcself::Kind::up_to_date: break;
    }
    return false;
}
