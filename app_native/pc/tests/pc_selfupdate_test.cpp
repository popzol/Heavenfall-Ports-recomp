// Host tests of pc_selfupdate.cpp (the PC program's own update): against a local server (test_server.h) through the test hooks
// of pc_release.cpp, with zips written here: the update's whole path (the files replaced, the old ones kept as .old until the
// next start, the player's own files untouched), a zip refused for each rule (a name leaving the folder, a link, two top
// folders, a backslash, a drive, two names that are one file, a missing program file...), a new program that does not
// answer --version with the tag (everything put back), an update cut short (the journal undone at the next start, even
// with the exe gone, and never the player's own names), a refused rename tried again, the lock, offline; a file a later
// release adds (unpacked, journalled, undone), a refused release remembered (not downloaded again), the screen closed
// during the update (cancelled until the journal, never restarted after), a junction in a deleted folder. The new program's
// `--version` is a stand-in that reads a VERSION= line from the file (the real program's answer is checked by the real run
// of tools in P2.md). Plain C++20, no framework; Windows only. Build and run: app_native/pc/tests/run_selfupdate_tests.sh
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "test_server.h"
#include "../pc_release.h"
#include "../pc_selfupdate.h"

#include <windows.h>

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

static const char* EXE = "MH4UHeavenfallPC.exe";
static const char* REPO = "popzol/Heavenfall-Ports-recomp";
static const char* ASSET = "MH4UHeavenfallPC-windows.zip";

static void Spit(const fs::path& p, const std::string& text) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream(p, std::ios::binary | std::ios::trunc) << text;
}
static std::string Slurp(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
// The folder as a map: relative name -> content ("" for a folder)
using Tree = std::map<std::string, std::string>;
static Tree Snapshot(const fs::path& dir) {
    Tree t;
    std::error_code ec;
    for (const auto& e : fs::recursive_directory_iterator(dir, ec)) {
        const std::string rel = fs::relative(e.path(), dir).generic_string();
        t[rel] = e.is_regular_file() ? Slurp(e.path()) : "";
    }
    return t;
}
static bool Has(const Tree& t, const std::string& name) { return t.count(name) != 0; }
static const char* kRefusedRecord = ".refused_update.json";  // (a refused release, remembered)
static Tree WithoutRecord(Tree t) {
    t.erase(kRefusedRecord);
    return t;
}

// ---- a zip, stored (no compression), with the attributes a test wants
struct ZEntry {
    std::string name, data;
    uint32_t unix_mode = 0x81A4;  // a regular file, rw-r--r--
    uint32_t attributes = 0;      // the Windows ones (0x400: a reparse point)
};
static uint32_t Crc(const std::string& s) {
    uint32_t c = 0xFFFFFFFFu;
    for (unsigned char b : s) {
        c ^= b;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
static void P16(std::string& s, uint16_t v) { s += static_cast<char>(v & 255), s += static_cast<char>(v >> 8); }
static void P32(std::string& s, uint32_t v) { P16(s, v & 0xFFFF), P16(s, static_cast<uint16_t>(v >> 16)); }
static std::string MakeZip(const std::vector<ZEntry>& entries) {
    std::string out, central;
    for (const ZEntry& e : entries) {
        const bool dir = !e.name.empty() && e.name.back() == '/';
        const uint32_t crc = dir ? 0 : Crc(e.data), size = dir ? 0 : static_cast<uint32_t>(e.data.size());
        const uint32_t at = static_cast<uint32_t>(out.size());
        P32(out, 0x04034b50), P16(out, 20), P16(out, 0), P16(out, 0), P16(out, 0), P16(out, 0x21);
        P32(out, crc), P32(out, size), P32(out, size), P16(out, static_cast<uint16_t>(e.name.size())), P16(out, 0);
        out += e.name;
        if (!dir) out += e.data;
        P32(central, 0x02014b50), P16(central, 3 << 8 | 20), P16(central, 20), P16(central, 0), P16(central, 0);
        P16(central, 0), P16(central, 0x21), P32(central, crc), P32(central, size), P32(central, size);
        P16(central, static_cast<uint16_t>(e.name.size())), P16(central, 0), P16(central, 0), P16(central, 0), P16(central, 0);
        P32(central, (e.unix_mode << 16) | e.attributes), P32(central, at);
        central += e.name;
    }
    const uint32_t cd_at = static_cast<uint32_t>(out.size());
    out += central;
    P32(out, 0x06054b50), P16(out, 0), P16(out, 0), P16(out, static_cast<uint16_t>(entries.size())), P16(out, static_cast<uint16_t>(entries.size()));
    P32(out, static_cast<uint32_t>(central.size())), P32(out, cd_at), P16(out, 0);
    return out;
}

// ---- the fixture: a program folder as version `v` makes it, and the zip of a release
static const char* kFiles[] = {"SDL3.dll", "zigcc.exe", "builder_tools.zip", "code_library_id.txt", "README.txt"};
static std::string ExeText(const std::string& version) { return "VERSION=" + version + "\nprogram\n"; }
static void MakeProgram(const fs::path& dir, const std::string& version, const std::string& mark) {
    std::error_code ec;
    fs::remove_all(dir, ec);
    Spit(dir / EXE, ExeText(version));
    for (const char* f : kFiles) Spit(dir / f, std::string(f) + " " + mark);
    Spit(dir / "cheats" / "comer_rapido.txt", "cheat " + mark);
    Spit(dir / "licenses" / "Windows.txt", "license " + mark);
    // the player's own files: an update never touches them
    Spit(dir / "mh4u-app.ini", "[Interface]\nLanguage=en\n");
    Spit(dir / "user" / "mh4u.ini", "own");
    Spit(dir / "heavenfall" / "installed.json", "{}");
    Spit(dir / "game_folder.txt", "C:/game\n");
}
static std::vector<ZEntry> ReleaseEntries(const std::string& version, const std::string& mark, const std::string& top = "MH4UHeavenfallPC") {
    std::vector<ZEntry> e;
    e.push_back({top + "/", "", 0x41ED});
    e.push_back({top + "/" + EXE, ExeText(version)});
    for (const char* f : kFiles) e.push_back({top + "/" + f, std::string(f) + " " + mark});
    e.push_back({top + "/cheats/", "", 0x41ED});
    e.push_back({top + "/cheats/comer_rapido.txt", "cheat " + mark});
    e.push_back({top + "/licenses/", "", 0x41ED});
    e.push_back({top + "/licenses/Windows.txt", "license " + mark});
    return e;
}

// The server answering the latest release with `zip`
struct Release {
    TestServer server;
    std::string tag, zip;
    Release() { _putenv_s("MH4UHF_TEST_API", server.base().c_str()); }
    ~Release() { _putenv_s("MH4UHF_TEST_API", ""); }
    void publish(const std::string& tag_, const std::string& zip_, const fs::path& scratch, const char* digest_override = nullptr) {
        tag = tag_, zip = zip_;
        Spit(scratch / "release.zip", zip);
        std::string hex;
        pcrel::sha256_file((scratch / "release.zip").string(), &hex);
        if (digest_override) hex = digest_override;
        const std::string url = std::string("https://github.com/") + REPO + "/releases/download/" + tag + "/" + ASSET;
        server.route(std::string("/api/repos/") + REPO + "/releases/latest").body =
            "{\"tag_name\": \"" + tag + "\", \"assets\": [{\"name\": \"" + ASSET + "\", \"size\": " + std::to_string(zip.size()) +
            ", \"digest\": \"sha256:" + hex + "\", \"browser_download_url\": \"" + url + "\"}]}";
        server.route(std::string("/github/") + REPO + "/releases/download/" + tag + "/" + ASSET).body = zip;
    }
};

static std::string g_lie;  // a version the stand-in answers instead of the file's ("" none)
static bool g_silent_failure = false;
static std::vector<std::pair<std::string, int>> g_progress;
static std::vector<std::string> g_log;
static std::string FakeVersion(const std::string& exe) {
    std::string text = Slurp(fs::path(exe));
    const size_t at = text.find("VERSION=");
    if (at == std::string::npos) return "";
    return text.substr(at + 8, text.find('\n', at) - at - 8);
}
static pcself::Config Config(const fs::path& dir, const std::string& current) {
    pcself::Config c;
    c.dir = dir.string();
    c.current_version = current;
    c.rename_seconds = 2;
    g_log.clear(), g_progress.clear();
    c.log = [](const std::string& l) { g_log.push_back(l); };
    c.progress = [](const std::string& t, int p) { g_progress.push_back({t, p}); };
    c.run_version = [](const std::string& exe, std::string* out) {
        if (g_silent_failure) return false;
        *out = (g_lie.empty() ? FakeVersion(exe) : g_lie) + "\n";
        return !out->empty();
    };
    return c;
}
static bool LeftOvers(const Tree& t) {
    for (const auto& [name, data] : t) {
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".old") == 0) return true;
        if (name.rfind(".update_", 0) == 0 && name != ".update_lock") return true;
        if (name.find(".undone") != std::string::npos) return true;
    }
    return false;
}

// ---- the tests
static void upToDate(const fs::path& work) {
    const fs::path dir = work / "prog";
    MakeProgram(dir, "1.2.0", "v1");
    const Tree before = Snapshot(dir);
    Release r;
    r.publish("v1.2.0", MakeZip(ReleaseEntries("1.2.0", "v2")), work);
    CHECK(pcself::update(Config(dir, "1.2.0")).kind == pcself::Kind::up_to_date);
    CHECK(Snapshot(dir) == before);
    r.publish("v1.1.0", MakeZip(ReleaseEntries("1.1.0", "v0")), work);  // (an older tag is no update either)
    CHECK(pcself::update(Config(dir, "1.2.0")).kind == pcself::Kind::up_to_date);
    CHECK(Snapshot(dir) == before);
}

static void updates(const fs::path& work) {
    const fs::path dir = work / "prog";
    MakeProgram(dir, "1.1.2", "v1");
    Release r;
    r.publish("v1.2.0", MakeZip(ReleaseEntries("1.2.0", "v2")), work);
    pcself::Config c = Config(dir, "1.1.2");
    const pcself::Result res = pcself::update(c);
    CHECK(res.kind == pcself::Kind::updated && res.tag == "v1.2.0");
    Tree t = Snapshot(dir);
    CHECK(t[EXE] == ExeText("1.2.0"));
    for (const char* f : kFiles) CHECK(t[f] == std::string(f) + " v2");
    CHECK(t["cheats/comer_rapido.txt"] == "cheat v2" && t["licenses/Windows.txt"] == "license v2");
    // the old files wait as .old (a running exe cannot be deleted)
    CHECK(t[std::string(EXE) + ".old"] == ExeText("1.1.2") && t["SDL3.dll.old"] == "SDL3.dll v1");
    CHECK(t["cheats.old/comer_rapido.txt"] == "cheat v1");
    // the player's own files are as they were, and there is no journal, no half-made folder
    CHECK(t["mh4u-app.ini"] == "[Interface]\nLanguage=en\n" && t["user/mh4u.ini"] == "own" && t["heavenfall/installed.json"] == "{}" &&
          t["game_folder.txt"] == "C:/game\n");
    CHECK(!Has(t, ".update_journal.json") && !Has(t, ".update_new") && !Has(t, ".update_dl"));
    // what the start screen was told: in order, and ending at the restart's
    CHECK(!g_progress.empty() && g_progress.front().second == 0);
    for (size_t i = 1; i < g_progress.size(); i++) CHECK(g_progress[i].second >= g_progress[i - 1].second);
    CHECK(g_progress.back().second >= 95);
    // the next start deletes the leftovers (recover with no journal), and nothing else
    CHECK(!pcself::recover(c));
    t = Snapshot(dir);
    CHECK(!LeftOvers(t) && t[EXE] == ExeText("1.2.0") && t["user/mh4u.ini"] == "own");
    // and now it is up to date
    CHECK(pcself::update(Config(dir, "1.2.0")).kind == pcself::Kind::up_to_date);
}

static void spanish(const fs::path& work) {
    CHECK(pcself::text_checking(true) != pcself::text_checking(false));
    CHECK(pcself::text_downloading(true) != pcself::text_downloading(false));
    CHECK(pcself::text_installing(true) != pcself::text_installing(false));
    CHECK(pcself::text_restarting(true) != pcself::text_restarting(false));
    (void)work;
}

// A release the update must refuse: nothing of the program changes, no leftover, no journal
static void refused(const fs::path& work, const char* what, const std::vector<ZEntry>& entries) {
    const fs::path dir = work / "prog_refused";
    MakeProgram(dir, "1.1.2", "v1");
    const Tree before = Snapshot(dir);
    Release r;
    r.publish("v1.2.0", MakeZip(entries), work);
    const pcself::Result res = pcself::update(Config(dir, "1.1.2"));
    if (res.kind != pcself::Kind::skipped) std::printf("  (%s was not refused)\n", what);
    CHECK(res.kind == pcself::Kind::skipped);
    const Tree after = WithoutRecord(Snapshot(dir));
    if (after != before) std::printf("  (%s changed the folder)\n", what);
    CHECK(after == before);
}
static void zipRules(const fs::path& work) {
    auto good = [] { return ReleaseEntries("1.2.0", "v2"); };
    {
        auto e = good();
        e.push_back({"MH4UHeavenfallPC/../outside.txt", "x"});
        refused(work, "a name with ..", e);
    }
    {
        auto e = good();
        e.push_back({"MH4UHeavenfallPC/cheats/../../outside.txt", "x"});
        refused(work, "a deep ..", e);
    }
    {
        auto e = good();
        e.push_back({"/etc/outside.txt", "x"});
        refused(work, "an absolute name", e);
    }
    {
        auto e = good();
        e.push_back({"C:/outside.txt", "x"});
        refused(work, "a drive", e);
    }
    {
        auto e = good();
        e.push_back({"MH4UHeavenfallPC/cheats\\evil.txt", "x"});
        refused(work, "a backslash", e);
    }
    {
        auto e = good();
        e.push_back({"Other/README.txt", "x"});
        refused(work, "a second top folder", e);
    }
    {
        auto e = good();
        e.push_back({"MH4UHeavenfallPC/cheats/link", "../../x", 0xA1FF});
        refused(work, "a symbolic link", e);
    }
    {
        auto e = good();
        e.push_back({"MH4UHeavenfallPC/cheats/junction", "", 0x41ED, 0x400});
        refused(work, "a reparse point", e);
    }
    {
        auto e = good();
        e.push_back({"MH4UHeavenfallPC/readme.TXT", "x"});  // (README.txt on Windows)
        refused(work, "two names that are one file", e);
    }
    {
        auto e = good();
        e.push_back({"MH4UHeavenfallPC/cheats/con.txt", "x"});
        refused(work, "a reserved name", e);
    }
    {
        auto e = good();
        e.push_back({"MH4UHeavenfallPC/cheats/a:b.txt", "x"});
        refused(work, "a colon", e);
    }
    {
        auto e = good();
        e.push_back({"MH4UHeavenfallPC/licenses/trailing.", "x"});
        refused(work, "a name ending in a dot", e);
    }
    {  // a program file missing
        std::vector<ZEntry> e;
        for (const ZEntry& z : good())
            if (z.name != "MH4UHeavenfallPC/zigcc.exe") e.push_back(z);
        refused(work, "a missing zigcc.exe", e);
    }
    {  // the exe is a folder
        std::vector<ZEntry> e;
        for (const ZEntry& z : good())
            if (z.name != std::string("MH4UHeavenfallPC/") + EXE) e.push_back(z);
        e.push_back({std::string("MH4UHeavenfallPC/") + EXE + "/", "", 0x41ED});
        refused(work, "the exe as a folder", e);
    }
    {  // a folder item as a file
        std::vector<ZEntry> e;
        for (const ZEntry& z : good())
            if (z.name.rfind("MH4UHeavenfallPC/cheats", 0) != 0) e.push_back(z);
        e.push_back({"MH4UHeavenfallPC/cheats", "x"});
        refused(work, "cheats as a file", e);
    }
    {  // a zip with everything under another top folder
        refused(work, "another folder name", ReleaseEntries("1.2.0", "v2", "SomethingElse"));
    }
    {  // not a zip at all
        const fs::path dir = work / "prog_notzip";
        MakeProgram(dir, "1.1.2", "v1");
        const Tree before = Snapshot(dir);
        Release r;
        r.publish("v1.2.0", "this is not a zip, only text that is long enough to look like one", work);
        CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::skipped);
        CHECK(WithoutRecord(Snapshot(dir)) == before);
    }
    {  // the player's own names are left out, not refused; a name a later release adds is unpacked (laterRelease)
        const fs::path dir = work / "prog_extra";
        MakeProgram(dir, "1.1.2", "v1");
        Release r;
        auto e = good();
        e.push_back({"MH4UHeavenfallPC/mh4u-app.ini", "[evil]\n"});  // (the player's own file: never replaced)
        e.push_back({"MH4UHeavenfallPC/user/mh4u.ini", "evil"});
        e.push_back({"MH4UHeavenfallPC/new_tool.exe", "unknown"});
        r.publish("v1.2.0", MakeZip(e), work);
        CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::updated);
        Tree t = Snapshot(dir);
        CHECK(t["mh4u-app.ini"] == "[Interface]\nLanguage=en\n" && t["user/mh4u.ini"] == "own" && t["new_tool.exe"] == "unknown");
    }
}

static void badRelease(const fs::path& work) {
    const fs::path dir = work / "prog_bad";
    MakeProgram(dir, "1.1.2", "v1");
    const Tree before = Snapshot(dir);
    {  // the digest is wrong: the download is refused, nothing changes
        Release r;
        r.publish("v1.2.0", MakeZip(ReleaseEntries("1.2.0", "v2")), work, std::string(64, 'a').c_str());
        CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::skipped);
        CHECK(Snapshot(dir) == before);
    }
    {  // a tag that is no version
        Release r;
        r.publish("nightly", MakeZip(ReleaseEntries("1.2.0", "v2")), work);
        CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::skipped);
        CHECK(Snapshot(dir) == before);
    }
    {  // offline: nothing listens
        _putenv_s("MH4UHF_TEST_API", "http://127.0.0.1:1");
        CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::skipped);
        CHECK(Snapshot(dir) == before);
        _putenv_s("MH4UHF_TEST_API", "");
    }
    {  // the server answers an error
        Release r;
        r.server.route(std::string("/api/repos/") + REPO + "/releases/latest").status = 500;
        r.server.route(std::string("/github/") + REPO + "/releases/latest/download/Heavenfall-release.json").status = 404;
        CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::skipped);
        CHECK(Snapshot(dir) == before);
    }
    {  // the API is refused, the release file answers
        Release r;
        r.publish("v1.2.0", MakeZip(ReleaseEntries("1.2.0", "v2")), work);
        const std::string body = r.server.route(std::string("/api/repos/") + REPO + "/releases/latest").body;
        r.server.route(std::string("/api/repos/") + REPO + "/releases/latest").status = 403;
        r.server.route(std::string("/api/repos/") + REPO + "/releases/latest").body = "rate limited";
        r.server.route(std::string("/github/") + REPO + "/releases/latest/download/Heavenfall-release.json").body = body;
        CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::updated);
        CHECK(Slurp(dir / EXE) == ExeText("1.2.0"));
    }
}

static void newProgramFails(const fs::path& work) {
    for (int mode = 0; mode < 3; mode++) {
        const fs::path dir = work / ("prog_fail" + std::to_string(mode));
        MakeProgram(dir, "1.1.2", "v1");
        const Tree before = Snapshot(dir);
        Release r;
        r.publish("v1.2.0", MakeZip(ReleaseEntries("1.2.0", "v2")), work);
        pcself::Config c = Config(dir, "1.1.2");
        // mode 0: the new program says another version; 1: it does not run; 2: it runs only before the swap
        if (mode == 0) g_lie = "9.9.9";
        if (mode == 1) g_silent_failure = true;
        if (mode == 2) {
            c.run_version = [dir](const std::string& exe, std::string* out) {
                if (fs::path(exe).parent_path() == dir) return false;  // (the placed one fails)
                *out = FakeVersion(exe) + "\n";
                return true;
            };
        }
        const pcself::Result res = pcself::update(c);
        g_lie.clear(), g_silent_failure = false;
        CHECK(res.kind == pcself::Kind::skipped);
        Tree after = Snapshot(dir);
        if (mode == 2) {  // (it was put back after the swap: the .old names are gone, the journal is gone)
            CHECK(!Has(after, ".update_journal.json") && !Has(after, ".update_new"));
            CHECK(after[EXE] == ExeText("1.1.2") && after["SDL3.dll"] == "SDL3.dll v1" && after["cheats/comer_rapido.txt"] == "cheat v1");
            CHECK(!LeftOvers(after));
            for (const auto& [name, data] : before) CHECK(after[name] == data);
        } else {
            CHECK(WithoutRecord(after) == before);
        }
        CHECK(Has(after, kRefusedRecord));  // (a release that does not answer as its tag is remembered)
    }
}

// An update cut short at a point, and the next start
static void cutShort(const fs::path& work) {
    const fs::path dir = work / "prog_cut";
    pcself::Config c = Config(dir, "1.1.2");
    // (the journal as the update writes it, names with a file that did not exist before: README.txt)
    auto journal = [&](const std::string& text) { Spit(dir / ".update_journal.json", text); };
    auto step = [&](const char* name, const std::string& new_text) {  // the old one aside, the new one in
        fs::rename(dir / name, dir / (std::string(name) + ".old"));
        Spit(dir / name, new_text);
    };
    {  // cut after the files, with the exe gone between its two moves
        MakeProgram(dir, "1.1.2", "v1");
        const Tree before = Snapshot(dir);
        journal("{\"format\": 1, \"from\": \"1.1.2\", \"to\": \"v1.2.0\", \"items\": [{\"name\": \"SDL3.dll\", \"had\": true}, "
                "{\"name\": \"cheats\", \"had\": true}, {\"name\": \"MH4UHeavenfallPC.exe\", \"had\": true}]}");
        step("SDL3.dll", "SDL3.dll v2");
        step("cheats", "");  // (replaced below by a folder)
        fs::remove(dir / "cheats");
        fs::create_directories(dir / "cheats");
        Spit(dir / "cheats" / "comer_rapido.txt", "cheat v2");
        fs::rename(dir / EXE, dir / (std::string(EXE) + ".old"));  // (the exe gone: its new one was not placed yet)
        CHECK(!fs::exists(dir / EXE));
        const bool exe_back = pcself::recover(c);
        CHECK(exe_back);  // (the caller starts the program again)
        const Tree after = Snapshot(dir);
        CHECK(after == before);
    }
    {  // cut with the new exe in place, before the commit
        MakeProgram(dir, "1.1.2", "v1");
        journal("{\"format\": 1, \"from\": \"1.1.2\", \"to\": \"v1.2.0\", \"items\": [{\"name\": \"SDL3.dll\", \"had\": true}, "
                "{\"name\": \"README.txt\", \"had\": false}, {\"name\": \"MH4UHeavenfallPC.exe\", \"had\": true}]}");
        step("SDL3.dll", "SDL3.dll v2");
        step(EXE, ExeText("1.2.0"));
        fs::remove(dir / "README.txt");  // (it was new: README.txt did not exist before)
        Spit(dir / "README.txt", "new readme");
        CHECK(pcself::recover(c));
        Tree after = Snapshot(dir);
        // (README.txt did not exist before: the journal says so, so it goes; here it did exist, and the test's before has it)
        CHECK(after[EXE] == ExeText("1.1.2") && after["SDL3.dll"] == "SDL3.dll v1" && !Has(after, ".update_journal.json"));
        CHECK(!Has(after, "README.txt") && !LeftOvers(after));
        CHECK(after["user/mh4u.ini"] == "own");
    }
    {  // the journal is the exe's only
        MakeProgram(dir, "1.1.2", "v1");
        journal("{\"format\": 1, \"items\": [{\"name\": \"MH4UHeavenfallPC.exe\", \"had\": true}]}");
        step(EXE, ExeText("1.2.0"));
        CHECK(pcself::recover(c));
        CHECK(Slurp(dir / EXE) == ExeText("1.1.2"));
    }
    {  // a journal that names what is not the program's own: left alone
        MakeProgram(dir, "1.1.2", "v1");
        const fs::path outside = work / "outside_target.txt";
        Spit(outside, "mine");
        Spit(dir / "mh4u-app.ini.old", "an old copy of the player's own");
        Spit(dir / "user.old", "also the player's");
        journal("{\"format\": 1, \"items\": [{\"name\": \"mh4u-app.ini\", \"had\": false}, {\"name\": \"user\", \"had\": false}, "
                "{\"name\": \"../outside_target.txt\", \"had\": false}, {\"name\": \"..\\\\x\", \"had\": true}, {\"name\": \"game_folder.txt\", \"had\": false}]}");
        CHECK(!pcself::recover(c));
        Tree t = Snapshot(dir);
        CHECK(t["mh4u-app.ini"] == "[Interface]\nLanguage=en\n" && t["user/mh4u.ini"] == "own" && t["game_folder.txt"] == "C:/game\n");
        CHECK(Slurp(outside) == "mine");
        CHECK(Has(t, "mh4u-app.ini.old") && Has(t, "user.old"));  // (not the program's names: never deleted)
        CHECK(!Has(t, ".update_journal.json"));
    }
    {  // a journal that is garbage: nothing is touched but the journal goes
        MakeProgram(dir, "1.1.2", "v1");
        const Tree before = Snapshot(dir);
        journal("not json at all {{{");
        CHECK(!pcself::recover(c));
        Tree t = Snapshot(dir);
        t.erase(".update_journal.json");
        CHECK(t == before);
    }
    {  // leftovers of a half-made update with no journal
        MakeProgram(dir, "1.1.2", "v1");
        Spit(dir / ".update_new" / "half.txt", "x");
        Spit(dir / ".update_dl" / "z.part", "x");
        Spit(dir / "SDL3.dll.old", "old");
        Spit(dir / "licenses.old" / "x.txt", "old");
        CHECK(!pcself::recover(c));
        CHECK(!LeftOvers(Snapshot(dir)));
    }
}

static void renames(const fs::path& work) {
    const fs::path dir = work / "prog_rename";
    MakeProgram(dir, "1.1.2", "v1");
    const Tree before = Snapshot(dir);
    Release r;
    r.publish("v1.2.0", MakeZip(ReleaseEntries("1.2.0", "v2")), work);
    // a file held open without sharing its name for rename (a scanner): refused for the whole wait, then put back
    HANDLE held = CreateFileW((dir / "zigcc.exe").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(held != INVALID_HANDLE_VALUE);
    pcself::Config c = Config(dir, "1.1.2");
    c.rename_seconds = 1;
    const ULONGLONG t0 = GetTickCount64();
    CHECK(pcself::update(c).kind == pcself::Kind::skipped);
    CHECK(GetTickCount64() - t0 >= 900);  // (it did wait)
    // (the files moved before the refused one were put back: the player's folder is as it was)
    CloseHandle(held);
    Tree after = Snapshot(dir);
    CHECK(!Has(after, ".update_journal.json") && !LeftOvers(after));
    for (const auto& [name, data] : before) CHECK(after[name] == data);
    // held for a second only: the move is tried again and goes through
    held = CreateFileW((dir / "zigcc.exe").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    std::thread release([&] {
        Sleep(1200);
        CloseHandle(held);
    });
    c = Config(dir, "1.1.2");
    c.rename_seconds = 20;
    CHECK(pcself::update(c).kind == pcself::Kind::updated);
    release.join();
    bool retried = false;
    for (const std::string& l : g_log) retried |= l.find("went through at try") != std::string::npos;
    CHECK(retried);
    CHECK(Slurp(dir / EXE) == ExeText("1.2.0") && Slurp(dir / "zigcc.exe") == "zigcc.exe v2");
}

static void lock(const fs::path& work) {
    const fs::path dir = work / "prog_lock";
    MakeProgram(dir, "1.1.2", "v1");
    const Tree before = Snapshot(dir);
    Release r;
    r.publish("v1.2.0", MakeZip(ReleaseEntries("1.2.0", "v2")), work);
    HANDLE other = CreateFileW((dir / ".update_lock").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    CHECK(other != INVALID_HANDLE_VALUE);
    CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::skipped);
    CloseHandle(other);
    CHECK(Snapshot(dir) == before);
    CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::updated);  // (the lock went with its holder)
    // an update the last start did not undo blocks a new one
    MakeProgram(dir, "1.1.2", "v1");
    Spit(dir / ".update_journal.json", "{}");
    CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::skipped);
}

// A release a later program version needs more of: every name the zip check accepts is unpacked, journalled, and undone
// with the rest (the audit's F4: the fixed list of today would have refused a new DLL for ever)
static void laterRelease(const fs::path& work) {
    const fs::path dir = work / "prog_later";
    MakeProgram(dir, "1.1.2", "v1");
    Spit(dir / "extra.dll", "extra v1");  // (a name only a later release knows, there already)
    Release r;
    auto e = ReleaseEntries("1.2.0", "v2");
    e.push_back({"MH4UHeavenfallPC/extra.dll", "extra v2"});
    e.push_back({"MH4UHeavenfallPC/second.dll", "second v2"});
    e.push_back({"MH4UHeavenfallPC/data/", "", 0x41ED});
    e.push_back({"MH4UHeavenfallPC/data/sub/table.bin", "table v2"});
    e.push_back({"MH4UHeavenfallPC/user/evil.ini", "evil"});  // (the player's own: never)
    e.push_back({"MH4UHeavenfallPC/game_folder.txt", "evil"});
    e.push_back({"MH4UHeavenfallPC/.hidden", "evil"});
    e.push_back({"MH4UHeavenfallPC/notes.old", "evil"});
    r.publish("v1.2.0", MakeZip(e), work);
    pcself::Config c = Config(dir, "1.1.2");
    CHECK(pcself::update(c).kind == pcself::Kind::updated);
    Tree t = Snapshot(dir);
    CHECK(t["extra.dll"] == "extra v2" && t["second.dll"] == "second v2" && t["data/sub/table.bin"] == "table v2");
    CHECK(t["extra.dll.old"] == "extra v1");
    CHECK(!Has(t, "user/evil.ini") && t["game_folder.txt"] == "C:/game\n" && !Has(t, ".hidden") && !Has(t, "notes.old"));
    CHECK(Has(t, ".update_done.json") && !Has(t, ".update_journal.json"));
    // the next start deletes what the update moved aside, the later names' too
    CHECK(!pcself::recover(c));
    t = Snapshot(dir);
    CHECK(!LeftOvers(t) && t["extra.dll"] == "extra v2" && !Has(t, ".update_done.json"));

    // an update cut short with a name only a later release has: undone with the rest
    MakeProgram(dir, "1.1.2", "v1");
    Spit(dir / "extra.dll", "extra v1");
    const Tree before = Snapshot(dir);
    Spit(dir / ".update_journal.json",
         "{\"format\": 1, \"from\": \"1.1.2\", \"to\": \"v1.2.0\", \"items\": [{\"name\": \"extra.dll\", \"had\": true}, "
         "{\"name\": \"second.dll\", \"had\": false}, {\"name\": \"data\", \"had\": false}]}");
    fs::rename(dir / "extra.dll", dir / "extra.dll.old");
    Spit(dir / "extra.dll", "extra v2");
    Spit(dir / "second.dll", "second v2");
    Spit(dir / "data" / "table.bin", "table v2");
    CHECK(!pcself::recover(c));
    CHECK(Snapshot(dir) == before);
}

// A release the program refused is not downloaded again at every start, until another release is out (F6)
static void refusedRemembered(const fs::path& work) {
    const fs::path dir = work / "prog_remember";
    MakeProgram(dir, "1.1.2", "v1");
    Release r;
    r.publish("v1.2.0", MakeZip(ReleaseEntries("1.2.0", "v2")), work);
    const std::string zip_route = std::string("/github/") + REPO + "/releases/download/v1.2.0/" + ASSET;
    g_lie = "9.9.9";  // (its exe answers another version)
    CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::skipped);
    const int downloads = r.server.snapshot(zip_route).requests;
    CHECK(downloads >= 1);
    CHECK(Has(Snapshot(dir), kRefusedRecord));
    g_lie.clear();
    // the same release again: no request for the zip, the folder as it was
    const Tree before = Snapshot(dir);
    const pcself::Result again = pcself::update(Config(dir, "1.1.2"));
    CHECK(again.kind == pcself::Kind::skipped);
    CHECK(r.server.snapshot(zip_route).requests == downloads);
    CHECK(Snapshot(dir) == before);
    bool said = false;
    for (const std::string& l : g_log) said |= l.find("refused before") != std::string::npos;
    CHECK(said);
    // the same tag with another file (the digest differs): tried
    r.publish("v1.2.0", MakeZip(ReleaseEntries("1.2.0", "v3")), work);
    CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::updated);
    CHECK(Slurp(dir / "SDL3.dll") == "SDL3.dll v3");
    CHECK(!Has(Snapshot(dir), kRefusedRecord));  // (the record goes when the release is not the one refused)
    // a zip refused for its names is remembered too, and a newer release is tried
    MakeProgram(dir, "1.1.2", "v1");
    auto bad = ReleaseEntries("1.2.0", "v2");
    bad.push_back({"MH4UHeavenfallPC/../outside.txt", "x"});
    r.publish("v1.3.0", MakeZip(bad), work);
    const std::string bad_route = std::string("/github/") + REPO + "/releases/download/v1.3.0/" + ASSET;
    CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::skipped);
    CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::skipped);
    CHECK(r.server.snapshot(bad_route).requests == 1);
    r.publish("v1.4.0", MakeZip(ReleaseEntries("1.4.0", "v4")), work);
    CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::updated);
    // a failure that is not the release's (the download cut off, offline) is not remembered
    MakeProgram(dir, "1.1.2", "v1");
    _putenv_s("MH4UHF_TEST_API", "http://127.0.0.1:1");
    CHECK(pcself::update(Config(dir, "1.1.2")).kind == pcself::Kind::skipped);
    CHECK(!Has(Snapshot(dir), kRefusedRecord));
}

// The start screen closed during the update (F3): cancelled until the journal is written, then finished and not restarted
static void screenClosed(const fs::path& work) {
    const fs::path dir = work / "prog_closed";
    Release r;
    r.publish("v1.2.0", MakeZip(ReleaseEntries("1.2.0", "v2")), work);
    // closed while it downloads: nothing changes, nothing is left
    {
        MakeProgram(dir, "1.1.2", "v1");
        const Tree before = Snapshot(dir);
        std::atomic<bool> closed{false};
        pcself::Config c = Config(dir, "1.1.2");
        c.cancel = &closed;
        c.progress = [&](const std::string&, int percent) {
            if (percent >= 5) closed = true;
        };
        const pcself::Result res = pcself::update(c);
        CHECK(res.kind == pcself::Kind::skipped && !res.restart);
        CHECK(WithoutRecord(Snapshot(dir)) == before);
        CHECK(!Has(Snapshot(dir), kRefusedRecord));  // (a closed screen is no refusal)
    }
    // closed while the files are unpacked and checked (60%): the same
    {
        MakeProgram(dir, "1.1.2", "v1");
        const Tree before = Snapshot(dir);
        std::atomic<bool> closed{false};
        pcself::Config c = Config(dir, "1.1.2");
        c.cancel = &closed;
        c.progress = [&](const std::string&, int percent) {
            if (percent >= 60) closed = true;
        };
        CHECK(pcself::update(c).kind == pcself::Kind::skipped);
        CHECK(Snapshot(dir) == before);
    }
    // closed once the files are being put in place (80%, the journal written): it is finished, and not restarted
    {
        MakeProgram(dir, "1.1.2", "v1");
        std::atomic<bool> closed{false};
        pcself::Config c = Config(dir, "1.1.2");
        c.cancel = &closed;
        c.progress = [&](const std::string&, int percent) {
            if (percent >= 80) closed = true;
        };
        const pcself::Result res = pcself::update(c);
        CHECK(res.kind == pcself::Kind::updated && !res.restart);
        CHECK(Slurp(dir / EXE) == ExeText("1.2.0") && Slurp(dir / "SDL3.dll") == "SDL3.dll v2");
        CHECK(!Has(Snapshot(dir), ".update_journal.json"));
    }
    // not closed: restarted as before
    {
        MakeProgram(dir, "1.1.2", "v1");
        const pcself::Result res = pcself::update(Config(dir, "1.1.2"));
        CHECK(res.kind == pcself::Kind::updated && res.restart);
    }
}

// A directory junction in a folder the program deletes is removed as a link: what it points to stays (libc++'s remove_all
// may descend into it)
static void junction(const fs::path& work) {
    const fs::path dir = work / "prog_junction", outside = work / "junction_target";
    MakeProgram(dir, "1.1.2", "v1");
    Spit(outside / "keep.txt", "the player's own");
    std::error_code ec;
    fs::create_directories(dir / ".update_new", ec);
    const std::string cmd = "cmd /c mklink /J \"" + (dir / ".update_new" / "link").make_preferred().string() + "\" \"" +
                            fs::path(outside).make_preferred().string() + "\" > nul";
    if (std::system(cmd.c_str()) != 0 || !fs::exists(dir / ".update_new" / "link" / "keep.txt")) {
        std::printf("  (no junction could be made here: junction test skipped)\n");
        return;
    }
    pcself::Config c = Config(dir, "1.1.2");
    CHECK(!pcself::recover(c));  // (.update_new is deleted)
    CHECK(!fs::exists(dir / ".update_new"));
    CHECK(Slurp(outside / "keep.txt") == "the player's own");
}

int main(int argc, char** argv) {
    const fs::path work = argc > 1 ? fs::path(argv[1]) : fs::temp_directory_path() / "pc_selfupdate_work";
    std::error_code ec;
    fs::remove_all(work, ec);
    fs::create_directories(work);
    CHECK(pcrel::test_hooks());
    upToDate(work);
    updates(work);
    spanish(work);
    zipRules(work);
    badRelease(work);
    newProgramFails(work);
    cutShort(work);
    renames(work);
    lock(work);
    laterRelease(work);
    refusedRemembered(work);
    screenClosed(work);
    junction(work);
    std::printf(failures ? "pc_selfupdate_test: %d FAILED\n" : "pc_selfupdate_test: all passed\n", failures);
    return failures;
}
