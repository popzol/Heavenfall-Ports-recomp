// Heavenfall for PC: the program's own update (pc_selfupdate.h).
#include "pc_selfupdate.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>

#include "pc_fsutil.h"
#include "pc_release.h"
#include "unzip.h"

#include <windows.h>  // (last: its macros)

namespace pcself {
namespace fs = std::filesystem;

namespace {

constexpr const char* kJournal = ".update_journal.json";
constexpr const char* kNew = ".update_new";
constexpr const char* kDownloads = ".update_dl";
constexpr const char* kLock = ".update_lock";
constexpr const char* kDone = ".update_done.json";      // the journal after the commit: what waits as <name>.old
constexpr const char* kRefused = ".refused_update.json";  // the release the program refused (tag, digest)

std::wstring W(const std::string& utf8) {
    if (utf8.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), w.data(), n);
    return w;
}
std::string U8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
fs::path P(const std::string& utf8) { return fs::path(W(utf8)); }
std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void Log(const Config& c, const std::string& line) {
    if (c.log) c.log(line);
}
void Progress(const Config& c, const std::string& text, int percent) {
    if (c.progress) c.progress(text, percent);
}

bool Exists(const fs::path& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
bool Cancelled(const Config& c) { return c.cancel != nullptr && c.cancel->load(); }
// Removed with its contents; false when something stayed (a running exe, a file held)
bool Remove(const fs::path& p) {
    if (!Exists(p)) return true;
    pcfs::remove_tree(p.wstring());  // (a junction inside goes as a link: libc++'s remove_all may descend into it)
    return !Exists(p);
}
// A running exe cannot be deleted but can be renamed: put aside under a name of its own, deleted at a later start
bool RemoveOrAside(const fs::path& p) {
    if (Remove(p)) return true;
    for (int n = 1; n < 100; n++) {
        const fs::path aside = fs::path(p.wstring() + L".undone" + (n > 1 ? L"-" + std::to_wstring(n) : L""));
        if (Exists(aside)) continue;
        if (MoveFileExW(p.c_str(), aside.c_str(), MOVEFILE_WRITE_THROUGH)) return true;
        break;
    }
    return false;
}

// A move Windows refuses is tried again for `seconds` (a virus scanner or the indexer holding a new file)
bool Move(const Config& c, const fs::path& from, const fs::path& to, std::string* why) {
    const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(c.rename_seconds) * 1000ull;
    for (int tries = 1;; tries++) {
        if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) {
            if (tries > 1) Log(c, "the move of " + U8(from.filename().wstring()) + " went through at try " + std::to_string(tries));
            return true;
        }
        const DWORD error = GetLastError();
        if (tries == 1 || GetTickCount64() >= deadline)
            Log(c, "Windows refused to move " + U8(from.wstring()) + " to " + U8(to.wstring()) + " (error " + std::to_string(error) + ")");
        if (GetTickCount64() >= deadline) {
            if (why) *why = "Windows refused to move " + U8(from.filename().wstring()) + " (error " + std::to_string(error) + ")";
            return false;
        }
        Sleep(250);
    }
}

// A file written and on the disk (not only in the cache) before any rename
bool WriteFlushed(const fs::path& p, const std::string& text) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    const bool ok = WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &wrote, nullptr) && wrote == text.size() && FlushFileBuffers(h);
    CloseHandle(h);
    return ok;
}
void FlushFile(const fs::path& p) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    FlushFileBuffers(h);
    CloseHandle(h);
}
std::string ReadAll(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

uint64_t FreeBytes(const fs::path& dir) {
    ULARGE_INTEGER free_bytes{};
    return GetDiskFreeSpaceExW(dir.c_str(), &free_bytes, nullptr, nullptr) ? free_bytes.QuadPart : ~0ull;
}

const Item* Known(const std::vector<Item>& items, const std::string& name) {
    for (const Item& i : items)
        if (i.name == name) return &i;
    return nullptr;
}
// The one place a name of the journal is trusted: a plain top-level name the program may own (OwnName, below)
bool OwnName(const std::string& name);

// ---- the journal
struct Entry {
    std::string name;
    bool had = false;  // there was a file or folder by this name before the update
};
std::string JournalText(const std::string& from, const std::string& to, const std::vector<Entry>& entries) {
    std::string s = "{\"format\": 1, \"from\": \"" + from + "\", \"to\": \"" + to + "\", \"items\": [";
    for (size_t i = 0; i < entries.size(); i++)
        s += std::string(i ? ", " : "") + "{\"name\": \"" + entries[i].name + "\", \"had\": " + (entries[i].had ? "true" : "false") + "}";
    return s + "]}\n";
}
std::vector<Entry> ParseJournal(const std::string& text) {
    std::vector<Entry> out;
    static const std::regex kEntry("\\{\\s*\"name\"\\s*:\\s*\"([^\"]+)\"\\s*,\\s*\"had\"\\s*:\\s*(true|false)\\s*\\}");
    for (std::sregex_iterator it(text.begin(), text.end(), kEntry), end; it != end; ++it) out.push_back({(*it)[1].str(), (*it)[2].str() == "true"});
    return out;
}

// What an update changed, put back: each name the journal lists that is the program's own. `.old` there: the old one back
// over whatever is in its place; none there: it was new (or never moved), and the new one goes. True when the exe was one
// of those put back.
struct Undone {
    bool ok = true;
    bool exe_back = false;
};
Undone Undo(const Config& c, const std::vector<Entry>& entries) {
    Undone u;
    const fs::path dir = P(c.dir);
    for (const Entry& e : entries) {
        if (!OwnName(e.name)) {
            Log(c, "undo: the journal names " + e.name + ", which is not one of the program's: left alone");
            continue;
        }
        const fs::path place = dir / W(e.name), old = dir / W(e.name + ".old");
        if (Exists(old)) {
            if (!RemoveOrAside(place)) {
                Log(c, "undo: could not clear " + e.name);
                u.ok = false;
                continue;
            }
            std::string why;
            if (!Move(c, old, place, &why)) {
                Log(c, "undo: " + why);
                u.ok = false;
                continue;
            }
            Log(c, "undo: " + e.name + " put back");
            if (e.name == c.exe_name) u.exe_back = true;
        } else if (!e.had && Exists(place)) {
            if (!RemoveOrAside(place)) u.ok = false;
            else Log(c, "undo: the new " + e.name + " taken out");
        }
    }
    return u;
}

// ---- running the new program's `--version`
bool RealRunVersion(const std::string& exe, std::string* out, int seconds) {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE read = nullptr, write = nullptr;
    if (!CreatePipe(&read, &write, &sa, 0)) return false;
    SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul;
    si.hStdOutput = write;
    si.hStdError = write;
    std::wstring cmd = L"\"" + W(exe) + L"\" --version";
    PROCESS_INFORMATION pi{};
    const bool started = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(write);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!started) {
        CloseHandle(read);
        return false;
    }
    // (read what it writes while it runs: a full pipe would hold it)
    std::string text;
    const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(seconds) * 1000ull;
    bool finished = false;
    for (;;) {
        DWORD avail = 0;
        while (PeekNamedPipe(read, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
            char buf[512];
            DWORD got = 0;
            if (!ReadFile(read, buf, sizeof buf, &got, nullptr) || got == 0) break;
            if (text.size() < 4096) text.append(buf, got);
        }
        if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) {
            finished = true;
            break;
        }
        if (GetTickCount64() >= deadline) break;
    }
    DWORD code = 1;
    if (finished) {
        GetExitCodeProcess(pi.hProcess, &code);
        DWORD avail = 0;
        while (PeekNamedPipe(read, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
            char buf[512];
            DWORD got = 0;
            if (!ReadFile(read, buf, sizeof buf, &got, nullptr) || got == 0) break;
            if (text.size() < 4096) text.append(buf, got);
        }
    } else {
        TerminateProcess(pi.hProcess, 1);  // (the process this update started, and no other)
        WaitForSingleObject(pi.hProcess, 2000);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(read);
    if (out) *out = text;
    return finished && code == 0;
}
// Whether the program at `exe` answers `--version` with `tag`
bool Answers(const Config& c, const std::string& exe, const std::string& tag, std::string* why) {
    std::string text;
    const bool ok = c.run_version ? c.run_version(exe, &text) : RealRunVersion(exe, &text, c.run_seconds);
    if (!ok) {
        if (why) *why = "the new program did not answer --version";
        return false;
    }
    std::string line = text.substr(0, text.find_first_of("\r\n"));
    pcrel::Version got, want;
    if (!pcrel::version_parse(line, &got) || !pcrel::version_parse(tag, &want) || got.compare(want) != 0) {
        if (why) *why = "the new program says " + line.substr(0, 40) + ", not " + tag;
        return false;
    }
    return true;
}

// ---- the zip's check (before anything is written)
struct ZipName {
    std::string name;
    uint64_t size = 0;
};
uint16_t U16(const unsigned char* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t U32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24); }
bool WindowsName(const std::string& seg) {
    if (seg.empty() || seg == "." || seg == ".." || seg.back() == '.' || seg.back() == ' ') return false;
    for (char ch : seg)
        if (static_cast<unsigned char>(ch) < 0x20 || static_cast<unsigned char>(ch) >= 0x7f || std::strchr("<>:\"|?*\\", ch)) return false;
    std::string base = Lower(seg.substr(0, seg.find('.')));
    while (!base.empty() && base.back() == ' ') base.pop_back();
    static const char* const reserved[] = {"con", "prn", "aux", "nul", "com1", "com2", "com3", "com4", "com5", "com6", "com7",
                                           "com8", "com9", "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};
    for (const char* r : reserved)
        if (base == r) return false;
    return true;
}
// Names that are the player's, never the program's: the settings and logs, the saves and folders of the player's own, what
// an update leaves aside or half made. A release carrying one of them has it left out (never replaced, undone or deleted)
bool ProtectedName(const std::string& name) {
    const std::string l = Lower(name);
    static const char* const own[] = {"user", "heavenfall", "game", "save_backups", "textures", "mods", "game_folder.txt",
                                      "save_folder.txt", "log.txt", "log_prev.txt", "log_prev2.txt"};
    for (const char* o : own)
        if (l == o) return true;
    const auto ends = [&](const char* suffix) {
        const size_t n = std::strlen(suffix);
        return l.size() >= n && l.compare(l.size() - n, n, suffix) == 0;
    };
    return l.empty() || l[0] == '.' || ends(".old") || ends(".ini") || ends(".log") || ends(".tmp") || ends(".part") ||
           l.find(".undone") != std::string::npos;
}
bool OwnName(const std::string& name) {
    return name.size() <= 100 && name.find('/') == std::string::npos && name.find('\\') == std::string::npos && WindowsName(name) &&
           !ProtectedName(name);
}

// What the zip holds that is unpacked (the names its check accepted, the player's own left out)
struct ZipInfo {
    std::vector<ZipName> names;        // the files
    std::map<std::string, bool> tops;  // the top-level names: true for a folder
};
// The zip's central directory read with the rules; "" when it is fine, else why not
std::string CheckZip(const Config& c, const std::vector<Item>& items, const std::string& zip, ZipInfo* info) {
    std::ifstream in(P(zip), std::ios::binary);
    if (!in) return "the zip cannot be read";
    in.seekg(0, std::ios::end);
    const int64_t size = in.tellg();
    if (size < 22) return "not a zip";
    const int64_t tail = std::min<int64_t>(size, 22 + 65535);
    std::vector<unsigned char> end(static_cast<size_t>(tail));
    in.seekg(size - tail);
    if (!in.read(reinterpret_cast<char*>(end.data()), tail)) return "the zip cannot be read";
    int64_t eocd = -1;
    for (int64_t i = tail - 22; i >= 0; i--)
        if (U32(&end[static_cast<size_t>(i)]) == 0x06054b50u) {
            eocd = i;
            break;
        }
    if (eocd < 0) return "not a zip";
    const unsigned char* e = &end[static_cast<size_t>(eocd)];
    const uint32_t count = U16(e + 10), cd_size = U32(e + 12), cd_off = U32(e + 16);
    if (count == 0xFFFF || cd_size == 0xFFFFFFFFu || cd_off == 0xFFFFFFFFu) return "a ZIP64 zip is not accepted";
    if (static_cast<int64_t>(cd_off) + cd_size > size) return "the zip is cut short";
    std::vector<unsigned char> cd(cd_size);
    in.seekg(cd_off);
    if (cd_size && !in.read(reinterpret_cast<char*>(cd.data()), cd_size)) return "the zip cannot be read";
    std::set<std::string> seen;
    std::set<std::string> have;  // the top-level names the items cover
    std::map<std::string, bool> tops;
    std::vector<ZipName> files;
    size_t at = 0;
    const std::string prefix = c.top_folder + "/";
    for (uint32_t n = 0; n < count; n++) {
        if (at + 46 > cd.size() || U32(&cd[at]) != 0x02014b50u) return "the zip's directory is damaged";
        const unsigned char* h = &cd[at];
        const uint16_t made = U16(h + 4), flags = U16(h + 8), name_len = U16(h + 28), extra_len = U16(h + 30), comment_len = U16(h + 32);
        const uint32_t usize = U32(h + 24), ext = U32(h + 38);
        if (at + 46 + name_len + extra_len + comment_len > cd.size()) return "the zip's directory is damaged";
        if (flags & 1) return "the zip has an encrypted file";
        std::string name(reinterpret_cast<const char*>(h + 46), name_len);
        at += 46u + name_len + extra_len + comment_len;
        // (links: a Unix symbolic link, or a Windows reparse point; devices and the like)
        const unsigned host = made >> 8;
        if (host == 3) {
            const uint32_t mode = ext >> 16;
            const uint32_t type = mode & 0xF000u;
            if (type != 0 && type != 0x8000u && type != 0x4000u) return "the zip has a link or a special file: " + name;
        }
        if (ext & 0x400u) return "the zip has a link: " + name;
        if (name.find('\\') != std::string::npos) return "a name in the zip has a backslash: " + name;
        if (name.rfind(prefix, 0) != 0) return "the zip is not one folder named " + c.top_folder + ": " + name;
        const bool folder = !name.empty() && name.back() == '/';
        std::string rel = name.substr(prefix.size());
        if (folder && !rel.empty()) rel.pop_back();
        if (rel.empty()) continue;  // the top folder's own entry
        for (size_t from = 0;;) {
            const size_t slash = rel.find('/', from);
            const std::string seg = rel.substr(from, slash == std::string::npos ? std::string::npos : slash - from);
            if (!WindowsName(seg)) return "a name Windows cannot write or that leaves the folder: " + name;
            if (slash == std::string::npos) break;
            from = slash + 1;
        }
        if (!seen.insert(Lower(rel)).second) return "two names in the zip are the same file on Windows: " + name;
        const std::string top = rel.substr(0, rel.find('/'));
        const bool is_top = rel == top;  // (the name's own entry, not something inside it)
        if (const Item* item = Known(items, top)) {
            if (item->dir && is_top && !folder) return "the zip has " + top + " as a file";
            if (!item->dir && (!is_top || folder)) return "the zip has " + top + " as a folder";
            have.insert(top);
        }
        if (!OwnName(top)) continue;  // (the player's own: not unpacked)
        const bool top_dir = !is_top || folder;
        const auto placed = tops.emplace(top, top_dir);
        if (!placed.second && placed.first->second != top_dir) return "a name in the zip is both a file and a folder: " + top;
        if (!folder) files.push_back({rel, usize});
    }
    for (const Item& i : items)
        if (i.required && !have.count(i.name)) return "the zip lacks " + i.name;
    if (info) info->names = files, info->tops = tops;
    return {};
}

// ---- the text
const char* T(bool es, const char* en, const char* sp) { return es ? sp : en; }

}  // namespace

std::string text_checking(bool es) { return T(es, "Checking for a new version", "Buscando una versión nueva"); }
std::string text_downloading(bool es) { return T(es, "Downloading the update", "Descargando la actualización"); }
std::string text_installing(bool es) { return T(es, "Installing the update", "Instalando la actualización"); }
std::string text_restarting(bool es) { return T(es, "Starting the new version", "Abriendo la versión nueva"); }

std::vector<Item> default_items(const std::string& exe_name) {
    return {{exe_name, false, true},          {"SDL3.dll", false, true},   {"zigcc.exe", false, true}, {"builder_tools.zip", false, true},
            {"code_library_id.txt", false, true}, {"README.txt", false, false}, {"cheats", true, false},   {"licenses", true, false}};
}

namespace {

// What an update moved aside is deleted: the .old of each item, and of each name its done file lists. False when a .old
// stayed (a file held); the done file goes when none did
bool CleanAside(const Config& c) {
    const fs::path dir = P(c.dir), done = dir / kDone;
    std::set<std::string> names;
    for (const Item& i : c.items) names.insert(i.name);
    if (Exists(done))
        for (const Entry& e : ParseJournal(ReadAll(done)))
            if (OwnName(e.name)) names.insert(e.name);
    bool all = true;
    for (const std::string& name : names) {
        if (!Remove(dir / W(name + ".old"))) all = false;
        for (int n = 1; n < 100; n++) Remove(dir / W(name + ".undone" + (n > 1 ? "-" + std::to_string(n) : "")));
    }
    if (all) Remove(done);
    return all;
}

// The release the program refused, remembered: tag, the zip's digest and why
struct RefusedRelease {
    std::string tag, sha256, why;
};
bool ReadRefused(const fs::path& file, RefusedRelease* out) {
    const std::string text = ReadAll(file);
    static const std::regex kRecord("\"tag\"\\s*:\\s*\"([^\"]*)\"\\s*,\\s*\"sha256\"\\s*:\\s*\"([^\"]*)\"\\s*,\\s*\"why\"\\s*:\\s*\"([^\"]*)\"");
    std::smatch m;
    if (!std::regex_search(text, m, kRecord)) return false;
    *out = {m[1].str(), m[2].str(), m[3].str()};
    return true;
}
void WriteRefused(const fs::path& file, const std::string& tag, const std::string& sha256, std::string why) {
    for (char& ch : why)
        if (ch == '"' || ch == '\\' || static_cast<unsigned char>(ch) < 0x20 || static_cast<unsigned char>(ch) >= 0x7f) ch = '\'';
    if (why.size() > 200) why.resize(200);
    WriteFlushed(file, "{\"tag\": \"" + tag + "\", \"sha256\": \"" + sha256 + "\", \"why\": \"" + why + "\"}\n");
}

}  // namespace

bool recover(const Config& config) {
    Config c = config;
    if (c.items.empty()) c.items = default_items(c.exe_name);
    const fs::path dir = P(c.dir), journal = dir / kJournal;
    bool exe_back = false;
    if (Exists(journal)) {
        Log(c, "an update was cut short: undoing it");
        const std::vector<Entry> entries = ParseJournal(ReadAll(journal));
        const Undone u = Undo(c, entries);
        exe_back = u.exe_back;
        if (u.ok) {
            Remove(journal);
            Log(c, "the update was undone");
        } else {
            Log(c, "the update could not be undone completely: the journal stays for the next start");
            return exe_back;
        }
    }
    // (the leftovers: what an update moved aside, the half-made folders)
    CleanAside(c);
    Remove(dir / kNew);
    Remove(dir / kDownloads);
    return exe_back;
}

Result update(const Config& config) {
    Config c = config;
    if (c.items.empty()) c.items = default_items(c.exe_name);
    Result r;
    const fs::path dir = P(c.dir), dl_dir = dir / kDownloads, new_dir = dir / kNew, journal = dir / kJournal, done = dir / kDone,
                   refused_file = dir / kRefused;
    const bool es = c.spanish;
    Progress(c, text_checking(es), 0);

    // one update at a time (the lock goes when the process ends, however it ends)
    struct Lock {
        HANDLE h;
        ~Lock() {
            if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        }
    } lock{CreateFileW((dir / kLock).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr)};
    if (lock.h == INVALID_HANDLE_VALUE) {
        r.why = "another update is running, or the program's folder cannot be written";
        return r;
    }
    if (Exists(journal)) {
        r.why = "an earlier update is not undone yet";
        return r;
    }
    if (Cancelled(c)) {
        r.why = "the start screen was closed";
        return r;
    }

    const pcrel::Answer answer = pcrel::latest(c.repository, c.release_file, {c.asset_name}, {}, c.cancel);
    if (!answer.ok) {
        r.why = std::string("no release: ") + (answer.refusal != pcrel::Refusal::none ? pcrel::refusal_name(answer.refusal) : pcrel::failure_name(answer.failure)) +
                (answer.detail.empty() ? "" : " (" + answer.detail + ")");
        return r;
    }
    const pcrel::Parsed need = pcrel::require(answer.release, {c.asset_name});
    if (!need.ok()) {
        r.why = std::string("the release is refused: ") + pcrel::refusal_name(need.refusal) + " " + need.detail;
        return r;
    }
    r.tag = answer.release.tag;
    const int newer = pcrel::version_newer(r.tag, c.current_version);
    if (newer < 0) {
        r.why = "the release's tag or this version is not a version: " + r.tag + " / " + c.current_version;
        return r;
    }
    if (newer == 0) {
        r.kind = Kind::up_to_date;
        Remove(refused_file);  // (what was refused is not the latest any more)
        Log(c, "the program is up to date (" + c.current_version + ", the latest is " + r.tag + ")");
        return r;
    }
    const pcrel::Asset* asset = answer.release.asset(c.asset_name);
    Log(c, "a newer version is out: " + r.tag + " (this is " + c.current_version + ")");

    // a release refused before (same tag, same file) is not downloaded again until another is out
    if (RefusedRelease before; Exists(refused_file) && ReadRefused(refused_file, &before)) {
        if (before.tag == r.tag && before.sha256 == asset->sha256) {
            r.why = "this release was refused before (" + before.why + "): not downloaded again until another one is out";
            Log(c, r.why);
            return r;
        }
        Remove(refused_file);
    }

    // room: four times the zip before the download, the exact size before unpacking
    if (FreeBytes(dir) < static_cast<uint64_t>(asset->size) * 4) {
        r.why = "not enough free space on the disk for the update";
        return r;
    }
    // what an earlier run left
    if (!CleanAside(c)) {
        r.why = "the old files of the last update cannot be deleted yet";
        return r;
    }
    Remove(new_dir);
    Remove(dl_dir);

    Progress(c, text_downloading(es), 5);
    const pcrel::Download got = pcrel::download(*asset, U8(dl_dir.wstring()), [&](int64_t done_bytes, int64_t total) {
        Progress(c, text_downloading(es), 5 + (total > 0 ? static_cast<int>(done_bytes * 55 / total) : 0));
    }, c.cancel);
    auto finish = [&](const std::string& why) {
        Remove(new_dir);
        Remove(dl_dir);
        r.kind = Kind::skipped;
        r.why = why;
        Log(c, "the update stopped, the program goes on as it is: " + why);
        return r;
    };
    // (a release that is wrong in itself: remembered, so that it is not downloaded again at each start)
    auto refuse = [&](const std::string& why) {
        WriteRefused(refused_file, r.tag, asset->sha256, why);
        return finish(why);
    };
    const std::string closed = "the start screen was closed";
    if (!got.ok()) {
        if (got.failure == pcrel::Failure::cancelled) return finish(closed);
        return finish(std::string("the download failed: ") + pcrel::failure_name(got.failure) + (got.detail.empty() ? "" : " (" + got.detail + ")"));
    }
    if (Cancelled(c)) return finish(closed);

    // the zip, checked before anything is written
    Progress(c, text_installing(es), 60);
    if (Cancelled(c)) return finish(closed);
    ZipInfo info;
    if (const std::string why = CheckZip(c, c.items, got.path, &info); !why.empty()) return refuse("the zip is refused: " + why);
    uint64_t unpacked = 0;
    for (const ZipName& n : info.names) unpacked += n.size;
    if (FreeBytes(dir) < unpacked + (8ull << 20)) return finish("not enough free space to unpack the update");

    // every name the check accepted is unpacked into .update_new, and reaches the disk before any rename
    Unzip z;
    if (unzip_open(&z, got.path.c_str()) != UNZIP_OK) {
        unzip_close(&z);
        return finish("the zip cannot be opened");
    }
    const std::string prefix = c.top_folder + "/";
    for (int i = 0; i < z.count; i++) {
        if (Cancelled(c)) {
            unzip_close(&z);
            return finish(closed);
        }
        const UnzipEntry& e = z.entries[i];
        const std::string whole = e.name;
        if (e.dir || whole.rfind(prefix, 0) != 0) continue;
        const std::string rel = whole.substr(prefix.size());
        if (info.tops.count(rel.substr(0, rel.find('/'))) == 0) continue;
        const fs::path out = new_dir / W(rel);
        std::error_code ec;
        fs::create_directories(out.parent_path(), ec);
        const UnzipResult result = unzip_extract(&z, i, U8(out.wstring()).c_str(), nullptr, nullptr);
        if (result != UNZIP_OK) {
            unzip_close(&z);
            return finish("unpacking " + rel + " failed");
        }
        FlushFile(out);
    }
    unzip_close(&z);
    for (const Item& i : c.items)
        if (i.required && !Exists(new_dir / W(i.name))) return refuse(i.name + " did not come out of the zip");

    // the new program on its own, before the old one is touched
    if (std::string why; !Answers(c, U8((new_dir / W(c.exe_name)).wstring()), r.tag, &why)) return refuse(why);
    if (Cancelled(c)) return finish(closed);  // (the last place the screen's closing stops it: nothing is changed yet)

    // the journal first; renaming it to the done file is the commit
    std::vector<Entry> entries;
    for (const auto& top : info.tops)
        if (Exists(new_dir / W(top.first))) entries.push_back({top.first, Exists(dir / W(top.first))});
    std::stable_sort(entries.begin(), entries.end(), [&](const Entry& a, const Entry& b) { return (a.name == c.exe_name) < (b.name == c.exe_name); });  // (the exe last)
    if (!WriteFlushed(journal, JournalText(c.current_version, r.tag, entries))) return finish("the journal cannot be written");

    // (from here the screen's closing no longer stops it: the files are put in place and the update finished)
    Progress(c, text_installing(es), 80);
    std::string why;
    bool placed = true, content = false;
    for (const Entry& e : entries) {
        const fs::path place = dir / W(e.name), old = dir / W(e.name + ".old");
        if (e.had && !Move(c, place, old, &why)) {
            placed = false;
            break;
        }
        if (!Move(c, new_dir / W(e.name), place, &why)) {
            placed = false;
            break;
        }
    }
    if (placed) {
        Progress(c, text_installing(es), 95);
        placed = Answers(c, U8((dir / W(c.exe_name)).wstring()), r.tag, &why);
        content = !placed;
    }
    if (placed) placed = Move(c, journal, done, &why);  // (the commit)
    if (!placed) {
        Log(c, "the update is put back: " + why);
        const Undone u = Undo(c, entries);
        if (u.ok) Remove(journal);  // (put back whole: nothing to undo at the next start)
        Remove(new_dir);
        Remove(dl_dir);
        if (content) WriteRefused(refused_file, r.tag, asset->sha256, why);
        r.kind = Kind::skipped;
        r.why = why;
        return r;
    }
    Remove(new_dir);
    Remove(dl_dir);
    Remove(refused_file);
    Log(c, "the program is " + r.tag + " now; the old files go at the next start");
    r.kind = Kind::updated;
    r.restart = !Cancelled(c);
    return r;
}

}  // namespace pcself
