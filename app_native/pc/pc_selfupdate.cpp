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

bool Exists(const fs::path& p) {
    std::error_code ec;
    return fs::exists(fs::symlink_status(p, ec));
}
// Removed with its contents; false when something stayed (a running exe, a file held)
bool Remove(const fs::path& p) {
    std::error_code ec;
    if (!Exists(p)) return true;
    SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
    fs::remove_all(p, ec);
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

// The one place a name of the journal is trusted: it must be one of the program's own
const Item* Known(const std::vector<Item>& items, const std::string& name) {
    for (const Item& i : items)
        if (i.name == name) return &i;
    return nullptr;
}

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
Undone Undo(const Config& c, const std::vector<Item>& items, const std::vector<Entry>& entries) {
    Undone u;
    const fs::path dir = P(c.dir);
    for (const Entry& e : entries) {
        const Item* item = Known(items, e.name);
        if (item == nullptr) {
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
// The names of the zip (its central directory) with the rules; "" when it is fine, else why not
std::string CheckZip(const Config& c, const std::vector<Item>& items, const std::string& zip, std::vector<ZipName>* names) {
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
        if (const Item* item = Known(items, top)) {
            const bool is_top = rel == top;  // (the item's own entry, not something inside it)
            if (item->dir && is_top && !folder) return "the zip has " + top + " as a file";
            if (!item->dir && (!is_top || folder)) return "the zip has " + top + " as a folder";
            have.insert(top);
        }
        if (names && !folder) names->push_back({rel, usize});
    }
    for (const Item& i : items)
        if (i.required && !have.count(i.name)) return "the zip lacks " + i.name;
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

bool recover(const Config& config) {
    Config c = config;
    if (c.items.empty()) c.items = default_items(c.exe_name);
    const fs::path dir = P(c.dir), journal = dir / kJournal;
    bool exe_back = false;
    if (Exists(journal)) {
        Log(c, "an update was cut short: undoing it");
        const std::vector<Entry> entries = ParseJournal(ReadAll(journal));
        const Undone u = Undo(c, c.items, entries);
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
    for (const Item& i : c.items) {
        Remove(dir / W(i.name + ".old"));
        for (int n = 1; n < 100; n++) Remove(dir / W(i.name + ".undone" + (n > 1 ? "-" + std::to_string(n) : "")));
    }
    Remove(dir / kNew);
    Remove(dir / kDownloads);
    return exe_back;
}

Result update(const Config& config) {
    Config c = config;
    if (c.items.empty()) c.items = default_items(c.exe_name);
    Result r;
    const fs::path dir = P(c.dir), dl_dir = dir / kDownloads, new_dir = dir / kNew, journal = dir / kJournal;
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

    const pcrel::Answer answer = pcrel::latest(c.repository, c.release_file, {c.asset_name});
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
        Log(c, "the program is up to date (" + c.current_version + ", the latest is " + r.tag + ")");
        return r;
    }
    const pcrel::Asset* asset = answer.release.asset(c.asset_name);
    Log(c, "a newer version is out: " + r.tag + " (this is " + c.current_version + ")");

    // room: four times the zip before the download, the exact size before unpacking
    if (FreeBytes(dir) < static_cast<uint64_t>(asset->size) * 4) {
        r.why = "not enough free space on the disk for the update";
        return r;
    }
    // what an earlier run left
    for (const Item& i : c.items)
        if (!Remove(dir / W(i.name + ".old"))) {
            r.why = i.name + ".old cannot be deleted yet";
            return r;
        }
    Remove(new_dir);
    Remove(dl_dir);

    Progress(c, text_downloading(es), 5);
    const pcrel::Download got = pcrel::download(*asset, U8(dl_dir.wstring()), [&](int64_t done, int64_t total) {
        Progress(c, text_downloading(es), 5 + (total > 0 ? static_cast<int>(done * 55 / total) : 0));
    });
    auto finish = [&](const std::string& why) {
        Remove(new_dir);
        Remove(dl_dir);
        r.kind = Kind::skipped;
        r.why = why;
        Log(c, "the update stopped, the program goes on as it is: " + why);
        return r;
    };
    if (!got.ok()) return finish(std::string("the download failed: ") + pcrel::failure_name(got.failure) + (got.detail.empty() ? "" : " (" + got.detail + ")"));

    // the zip, checked before anything is written
    Progress(c, text_installing(es), 60);
    std::vector<ZipName> names;
    if (const std::string why = CheckZip(c, c.items, got.path, &names); !why.empty()) return finish("the zip is refused: " + why);
    uint64_t unpacked = 0;
    for (const ZipName& n : names) unpacked += n.size;
    if (FreeBytes(dir) < unpacked + (8ull << 20)) return finish("not enough free space to unpack the update");

    // only the program's own files are unpacked, into .update_new, and reach the disk
    Unzip z;
    if (unzip_open(&z, got.path.c_str()) != UNZIP_OK) {
        unzip_close(&z);
        return finish("the zip cannot be opened");
    }
    const std::string prefix = c.top_folder + "/";
    for (int i = 0; i < z.count; i++) {
        const UnzipEntry& e = z.entries[i];
        const std::string whole = e.name;
        if (e.dir || whole.rfind(prefix, 0) != 0) continue;
        const std::string rel = whole.substr(prefix.size());
        if (Known(c.items, rel.substr(0, rel.find('/'))) == nullptr) continue;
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
        if (i.required && !Exists(new_dir / W(i.name))) return finish(i.name + " did not come out of the zip");

    // the new program on its own, before the old one is touched
    if (std::string why; !Answers(c, U8((new_dir / W(c.exe_name)).wstring()), r.tag, &why)) return finish(why);

    // the journal first; deleting it is the commit
    std::vector<Entry> entries;
    for (const Item& i : c.items)
        if (Exists(new_dir / W(i.name))) entries.push_back({i.name, Exists(dir / W(i.name))});
    std::stable_sort(entries.begin(), entries.end(), [&](const Entry& a, const Entry& b) { return (a.name == c.exe_name) < (b.name == c.exe_name); });  // (the exe last)
    if (!WriteFlushed(journal, JournalText(c.current_version, r.tag, entries))) return finish("the journal cannot be written");

    Progress(c, text_installing(es), 80);
    std::string why;
    bool placed = true;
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
    }
    if (!placed) {
        Log(c, "the update is put back: " + why);
        const Undone u = Undo(c, c.items, entries);
        if (u.ok) Remove(journal);  // (put back whole: nothing to undo at the next start)
        Remove(new_dir);
        Remove(dl_dir);
        r.kind = Kind::skipped;
        r.why = why;
        return r;
    }
    Remove(journal);  // (the commit)
    Remove(new_dir);
    Remove(dl_dir);
    Log(c, "the program is " + r.tag + " now; the old files go at the next start");
    r.kind = Kind::updated;
    return r;
}

}  // namespace pcself
