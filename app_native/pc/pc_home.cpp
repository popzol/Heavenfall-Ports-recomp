// Heavenfall for PC: the mod's install and update (pc_home.h). Files by their UTF-8 names through Windows' wide calls;
// the JSON read by Heavenfall's strict reader (heavenfall/c/json.c), the mod made by its applier (heavenfall/jni/hf_core.c,
// the Android app's), the releases by pc_release.cpp.
#include "pc_home.h"
#include "../../heavenfall/save_snapshots.h"

#include <windows.h>
#include <fcntl.h>
#include <io.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <thread>

extern "C" {
#include "hf_core.h"
#include "json.h"
#include "sha256.h"
}

#include "pc_fsutil.h"
#include "pc_home_editions.h"  // (kHfEditionsJson: the app's editions.json, made by pc.cmake or tests/run_tests.sh)

namespace hfhome {

namespace {

namespace fs = std::filesystem;

const char* T(bool es, const char* en, const char* es_text) { return es ? es_text : en; }

// ---- files by UTF-8 names
std::wstring Wide(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w.size() >= MAX_PATH-12 ? saves::disk::Native(w) : w;
}
std::string Narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
fs::path P(const std::string& utf8) { return saves::PathOf(utf8); }
std::string U(const fs::path& p) { return Narrow(p.wstring()); }

bool Exists(const std::string& path) { return GetFileAttributesW(Wide(path).c_str()) != INVALID_FILE_ATTRIBUTES; }
bool IsDir(const std::string& path) {
    const DWORD a = GetFileAttributesW(Wide(path).c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
bool IsFile(const std::string& path) {
    const DWORD a = GetFileAttributesW(Wide(path).c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
int64_t SizeOf(const std::string& path) {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(Wide(path).c_str(), GetFileExInfoStandard, &d) || (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return -1;
    return (static_cast<int64_t>(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
}
// The time a file was last written, in milliseconds since 1970 (as Java's File.lastModified); -1 none
int64_t ModifiedMs(const std::string& path) {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(Wide(path).c_str(), GetFileExInfoStandard, &d)) return -1;
    const int64_t ticks = (static_cast<int64_t>(d.ftLastWriteTime.dwHighDateTime) << 32) | d.ftLastWriteTime.dwLowDateTime;
    return ticks / 10000 - 11644473600000LL;
}
bool MakeDirs(const std::string& path) {
    if (path.size() >= MAX_PATH-12) try {
        saves::disk::create_directories(P(path));
        return true;
    } catch (const std::exception&) { return false; }
    std::error_code ec;
    fs::create_directories(P(path), ec);
    return IsDir(path);
}
std::string Parent(const std::string& path) {
    const size_t at = path.find_last_of("/\\");
    return at == std::string::npos ? std::string() : path.substr(0, at);
}

// Windows' renames and deletes fail now and then while another program (an antivirus, the search's indexer) has a file
// of the folder open: each is tried again for about two seconds
bool Retried(const std::function<bool()>& step) {
    for (int i = 0; i < 20; i++) {
        if (step()) return true;
        const DWORD e = GetLastError();
        if (e != ERROR_ACCESS_DENIED && e != ERROR_SHARING_VIOLATION && e != ERROR_LOCK_VIOLATION && e != ERROR_DIR_NOT_EMPTY) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return false;
}
// A folder or file renamed in place (never over another)
bool Move(const std::string& from, const std::string& to) {
    const std::wstring a = Wide(from), b = Wide(to);
    return Retried([&] { return MoveFileExW(a.c_str(), b.c_str(), MOVEFILE_WRITE_THROUGH) != 0; });
}
void DeleteTree(const std::string& path) {
    if (!Exists(path)) return;
    const std::wstring p = saves::disk::Native(P(path));
    for (int i = 0; i < 20; i++) {
        pcfs::remove_tree(p);  // (not remove_all: under libc++ on Windows it descends into a junction and deletes its target)
        if (!Exists(path)) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}
bool ReadText(const std::string& path, std::string* out, size_t max = 4u << 20) {
    out->clear();
    std::FILE* f = _wfopen(Wide(path).c_str(), L"rb");
    if (f == nullptr) return false;
    char buf[8192];
    size_t n;
    bool ok = true;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
        out->append(buf, n);
        if (out->size() > max) {
            ok = false;
            break;
        }
    }
    if (std::ferror(f)) ok = false;
    std::fclose(f);
    return ok;
}
// Written whole or not at all: a temporary file flushed to the disk, renamed over the old one
bool WriteAtomic(const std::string& path, const std::string& data) {
    const std::string temp = path + ".tmp";
    std::FILE* f = _wfopen(Wide(temp).c_str(), L"wb");
    if (f == nullptr) return false;
    bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size() && std::fflush(f) == 0 && _commit(_fileno(f)) == 0;
    ok = std::fclose(f) == 0 && ok;
    const std::wstring a = Wide(temp), b = Wide(path);
    if (ok) ok = Retried([&] { return MoveFileExW(a.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0; });
    if (!ok) DeleteFileW(a.c_str());
    return ok;
}
// A copy checked by its size; the folders on the way made
bool CopyFileChecked(const std::string& from, const std::string& to, std::string* error) {
    MakeDirs(Parent(to));
    if (!CopyFileW(Wide(from).c_str(), Wide(to).c_str(), FALSE) || SizeOf(from) != SizeOf(to)) {
        *error = "could not copy " + from + " (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    return true;
}
bool CopyTree(const std::string& from, const std::string& to, std::string* error) try {
    if (!MakeDirs(to)) {
        *error = "could not make " + to;
        return false;
    }
    for (auto& f : saves::disk::Children(P(from))) {
        const std::string name = U(f.filename());
        saves::Require(!saves::disk::is_symlink(f));
        if (saves::disk::is_directory(f)) {
            if (!CopyTree(from + "/" + name, to + "/" + name, error)) return false;
        } else if (!CopyFileChecked(from + "/" + name, to + "/" + name, error)) {
            return false;
        }
    }
    return true;
} catch (const std::exception& e) {
    *error = "could not copy " + from + ": " + e.what();
    return false;
}
std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) a++;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) b--;
    return s.substr(a, b - a);
}
std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string Hex(const uint8_t* bytes, size_t n) {
    static const char digits[] = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; i++) s += digits[bytes[i] >> 4], s += digits[bytes[i] & 15];
    return s;
}
bool Cancelled(const std::atomic<bool>* cancel) { return cancel != nullptr && cancel->load(); }
int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}
bool AllOf(const std::string& s, const char* letters, size_t min, size_t max) {
    if (s.size() < min || s.size() > max) return false;
    return s.find_first_not_of(letters) == std::string::npos;
}
constexpr const char* kAlnum = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";

// ---- JSON (as pc_release.cpp's Doc: a field has the type asked, or it is absent)
struct Doc {
    const std::string& text;
    std::vector<JsonTok> toks;
    int count = 0;
    explicit Doc(const std::string& t) : text(t) {
        for (size_t cap = 256;; cap *= 4) {
            toks.resize(cap);
            count = json_parse(text.data(), text.size(), toks.data(), static_cast<int>(cap));
            if (count != JSON_E_TOKENS || cap > text.size()) break;
        }
    }
    bool ok() const { return count > 0 && toks[0].type == JT_OBJECT; }
    int find(int obj, const char* key) const { return json_find(text.data(), toks.data(), obj, key); }
    bool has(int obj, const char* key) const { return find(obj, key) >= 0; }
    std::string raw(int t) const {
        return text.substr(static_cast<size_t>(toks[t].start), static_cast<size_t>(toks[t].end - toks[t].start));
    }
    bool string_at(int t, std::string* out) const {
        if (t < 0 || toks[t].type != JT_STRING) return false;
        const std::string r = raw(t);
        if (r.find("\\u0000") != std::string::npos) return false;
        std::vector<char> buf(r.size() + 8);
        if (json_string(text.data(), &toks[t], buf.data(), buf.size()) < 0) return false;
        out->assign(buf.data());
        return true;
    }
    bool string(int obj, const char* key, std::string* out) const { return string_at(find(obj, key), out); }
    // A whole number (an optional minus, digits) that fits an int64, as org.json's Integer or Long
    bool integer(int obj, const char* key, int64_t* out) const {
        const int t = find(obj, key);
        if (t < 0 || toks[t].type != JT_PRIM) return false;
        const std::string r = raw(t);
        const bool minus = !r.empty() && r[0] == '-';
        const std::string digits = minus ? r.substr(1) : r;
        if (digits.empty() || digits.size() > 19 || digits.find_first_not_of("0123456789") != std::string::npos) return false;
        uint64_t v = 0;
        for (char c : digits) {
            if (v > (UINT64_MAX - 9) / 10) return false;
            v = v * 10 + static_cast<uint64_t>(c - '0');
        }
        if (v > static_cast<uint64_t>(INT64_MAX)) return false;
        *out = minus ? -static_cast<int64_t>(v) : static_cast<int64_t>(v);
        return true;
    }
    bool boolean(int obj, const char* key, bool* out) const {
        const int t = find(obj, key);
        if (t < 0 || toks[t].type != JT_PRIM) return false;
        const std::string r = raw(t);
        if (r != "true" && r != "false") return false;
        *out = r == "true";
        return true;
    }
};

// A JSON string as org.json writes it (JSONStringer.string: '"', '\\' and '/' escaped, controls as \t \b \n \r \f or \u)
std::string Quoted(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '/': out += "\\/"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\f': out += "\\f"; break;
            default:
                if (c <= 0x1F) {
                    char u[8];
                    std::snprintf(u, sizeof u, "\\u%04x", c);
                    out += u;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out + "\"";
}

}  // namespace

// ---- the game's region ------------------------------------------------------------------------------------------

std::string region_of_title(uint64_t id) {
    const uint64_t high = id >> 32, unique = id & 0xFFFFFFFFull;
    if (high != 0x00040000ull && high != 0x0004000Eull) return "";  // (the game's, or its update's)
    return unique == 0x00126300ull ? kUsa : unique == 0x00126100ull ? kEur : "";
}
bool region_known(const std::string& region) { return region == kUsa || region == kEur; }
std::string region_save_title(const std::string& region) { return region == kEur ? "00126100" : "00126300"; }
std::string region_extdata(const std::string& region) { return region == kEur ? "00001261" : "00001263"; }
int mod_folder_rank(const std::string& name, const std::string& region) {
    if (name.size() != 16 || name.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return 4;
    const uint64_t id = std::strtoull(name.c_str(), nullptr, 16);
    const std::string of = region_of_title(id);
    if (of.empty()) return 5;
    return (of == region ? 0 : 2) + ((id >> 32) == 0x0004000Eull ? 1 : 0);
}

// ---- the editions table -----------------------------------------------------------------------------------------

std::string Edition::set(const std::string& key) const {
    for (const auto& [k, file] : sets)
        if (k == key) return file;
    return "";
}
std::string Edition::set_name(const std::string& region, bool xx, const std::string& variant, bool mh4g) const {
    return set(variant_set_key(region, xx, variant, mh4g));
}
bool Edition::offers_mh4g() const {
    for (const auto& kv : sets)
        if (kv.first.find("_4g") != std::string::npos) return true;
    return false;
}
std::vector<std::string> Edition::wanted_names() const {
    std::vector<std::string> names;
    for (const auto& kv : sets) names.push_back(kv.second);
    if (!shared_file.empty()) names.push_back(shared_file);
    return names;
}
const Edition* Editions::by_id(const std::string& id) const {
    for (const Edition& e : list)
        if (e.id == id) return &e;
    return nullptr;
}

namespace {
bool Repository(const std::string& s) {
    const size_t slash = s.find('/');
    const char* ok = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-";
    return slash != std::string::npos && slash > 0 && s.find('/', slash + 1) == std::string::npos &&
           AllOf(s.substr(0, slash), ok, 1, 200) && AllOf(s.substr(slash + 1), ok, 1, 200);
}
bool FileName(const std::string& s) { return AllOf(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-", 1, 96); }
}  // namespace

bool editions_parse(const std::string& json, Editions* out, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = "editions.json: " + why;
        return false;
    };
    Doc d(json);
    if (!d.ok()) return fail("not a JSON object");
    int64_t format = 0;
    if (!d.integer(0, "format", &format) || format != 1) return fail("format is not 1");
    const int app = d.find(0, "app");
    if (app < 0 || d.toks[app].type != JT_OBJECT) return fail("no app");
    Editions e;
    if (!d.string(app, "repository", &e.app_repository) || !Repository(e.app_repository)) return fail("app has no good repository");
    if (!d.string(app, "apk", &e.app_apk) || !FileName(e.app_apk)) return fail("app has no good file name for apk");
    if (!d.string(app, "release_file", &e.app_release_file) || !FileName(e.app_release_file))
        return fail("app has no good file name for release_file");
    const int arr = d.find(0, "editions");
    if (arr < 0 || d.toks[arr].type != JT_ARRAY || d.toks[arr].size == 0) return fail("no editions");
    for (int i = arr + 1; i < d.toks[arr].next; i = d.toks[i].next) {
        if (d.toks[i].type != JT_OBJECT) return fail("an edition is not an object");
        Edition ed;
        if (!d.string(i, "id", &ed.id) || !AllOf(ed.id, "abcdefghijklmnopqrstuvwxyz0123456789_", 1, 24))
            return fail("an edition without a good id");
        if (!d.string(i, "name", &ed.name) || Trim(ed.name).empty()) return fail(ed.id + " has no name");
        if (!d.string(i, "title", &ed.title) || !AllOf(ed.title, "0123456789ABCDEFabcdef", 16, 16) ||
            !d.string(i, "update_title", &ed.update_title) || !AllOf(ed.update_title, "0123456789ABCDEFabcdef", 16, 16))
            return fail(ed.id + " has a title that is not 16 hex digits");
        for (char& c : ed.title) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        for (char& c : ed.update_title) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        // each region's titles (a table before the European game: none, the American ones above are the only)
        if (d.has(i, "titles")) {
            const int titles = d.find(i, "titles");
            if (d.toks[titles].type != JT_OBJECT) return fail(ed.id + " has titles that are not an object");
            for (int k = titles + 1; k < d.toks[titles].next; k = d.toks[k + 1].next) {
                std::string region, title, update_title;
                if (!d.string_at(k, &region) || !AllOf(region, "abcdefghijklmnopqrstuvwxyz", 1, 8) || d.toks[k + 1].type != JT_OBJECT ||
                    !d.string(k + 1, "title", &title) || !AllOf(title, "0123456789ABCDEFabcdef", 16, 16) ||
                    !d.string(k + 1, "update_title", &update_title) || !AllOf(update_title, "0123456789ABCDEFabcdef", 16, 16))
                    return fail(ed.id + " has a region's titles that are not two titles of 16 hex digits");
                for (char& c : title) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                for (char& c : update_title) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                ed.titles.emplace_back(region, std::make_pair(title, update_title));
            }
        }
        const int sets = d.find(i, "sets");
        if (sets < 0 || d.toks[sets].type != JT_OBJECT || d.toks[sets].size == 0) return fail(ed.id + " has no sets");
        for (int k = sets + 1; k < d.toks[sets].next; k = d.toks[k + 1].next) {
            std::string key, file;
            if (!d.string_at(k, &key) || !d.string_at(k + 1, &file) || !FileName(file))
                return fail(ed.id + " has no good file name for " + key);
            ed.sets.emplace_back(key, file);
        }
        if (d.has(i, "shared_file") && (!d.string(i, "shared_file", &ed.shared_file) || !FileName(ed.shared_file)))
            return fail(ed.id + " has no good file name for shared_file");
        if (!d.string(i, "repository", &ed.repository) || !Repository(ed.repository)) return fail(ed.id + " has no good repository");
        if (!d.string(i, "release_file", &ed.release_file) || !FileName(ed.release_file))
            return fail(ed.id + " has no good file name for release_file");
        const std::vector<std::string> names = ed.wanted_names();
        for (size_t a = 0; a < names.size(); a++)
            for (size_t b = 0; b < a; b++)
                if (names[a] == names[b]) return fail(ed.id + " names " + names[a] + " twice");
        if (e.by_id(ed.id) != nullptr) return fail("edition " + ed.id + " twice");
        e.list.push_back(ed);
    }
    *out = e;
    return true;
}

const Editions& editions() {
    static const Editions table = [] {
        Editions e;
        std::string error;
        if (!editions_parse(kHfEditionsJson, &e, &error)) std::fprintf(stderr, "[heavenfall] the bundled %s\n", error.c_str());
        return e;
    }();
    return table;
}

// ---- variants ---------------------------------------------------------------------------------------------------

std::string variant_set_key(const std::string& region, bool xx, const std::string& variant, bool mh4g) {
    const std::string base = region + (xx ? "_xx" : "") + (mh4g ? "_4g" : "");
    return variant.empty() ? base : base + "." + variant;
}
bool variant_known(const std::string& v) {
    return v.empty() || v == "HUD90" || v == "HUD80" || v == "HUD70" || v == "HUD60" || v == "HUD50" || v == hfopt::kTwoScreens;
}
std::string variant_effective(const std::string& wanted, bool carried) { return wanted.empty() || !carried ? "" : wanted; }
hfopt::Options options_for_variant(hfopt::Options o, const std::string& variant) {
    if (variant == hfopt::kTwoScreens) {
        o.single_screen = false;
    } else {
        o.single_screen = true;
        o.hud_size = variant.empty() ? hfopt::kHudDefault : hfopt::variant_hud_size(variant);
    }
    return o;
}

// ---- installed.json ---------------------------------------------------------------------------------------------

std::string Installed::to_json() const {
    std::string s = "{\"format\":" + std::to_string(kInstalledFormat);
    s += ",\"edition\":" + Quoted(edition);
    s += ",\"mod_version\":" + Quoted(mod_version);
    s += ",\"set_name\":" + Quoted(set_name);
    s += ",\"set_sha256\":" + Quoted(set_sha256);
    s += std::string(",\"xx\":") + (xx ? "true" : "false");
    if (mh4g) s += ",\"mh4g\":true";
    s += ",\"code_sha256\":" + Quoted(code_sha256);
    s += ",\"mod_code_sha256\":" + Quoted(mod_code_sha256);
    s += ",\"library_id\":" + Quoted(library_id);
    s += ",\"library_code_sha256\":" + Quoted(library_code_sha256);
    if (has_library) {
        s += ",\"library_sha256\":" + Quoted(library_file.sha256);
        s += ",\"library_size\":" + std::to_string(library_file.size);
        s += ",\"library_modified_ms\":" + std::to_string(library_file.modified_ms);
        if (!library_key.empty()) s += ",\"library_key\":" + Quoted(library_key);
    }
    if (full_build_s > 0) s += ",\"full_build_s\":" + std::to_string(full_build_s);
    if (!variant.empty()) s += ",\"variant\":" + Quoted(variant);
    s += ",\"region\":" + Quoted(region);
    return s + "}";
}

Installed Installed::applied(const std::string& version, const std::string& set, const std::string& set_sha, bool with_xx,
                             const std::string& code, const std::string& mod_code, const std::string& variant_name) const {
    Installed n = *this;
    n.mod_version = version, n.set_name = set, n.set_sha256 = set_sha, n.xx = with_xx;
    n.code_sha256 = code, n.mod_code_sha256 = mod_code, n.variant = variant_name;
    return n;
}
Installed Installed::fresh(const std::string& edition, const std::string& version, const std::string& set,
                           const std::string& set_sha, bool with_xx, const std::string& code, const std::string& mod_code,
                           const std::string& variant_name) {
    Installed n;
    n.edition = edition, n.mod_version = version, n.set_name = set, n.set_sha256 = set_sha, n.xx = with_xx;
    n.code_sha256 = code, n.mod_code_sha256 = mod_code, n.variant = variant_name;
    return n;
}
Installed Installed::with_library(const std::string& id, const std::string& built_from, const LibraryFile& file) const {
    Installed n = *this;
    n.library_id = id, n.library_code_sha256 = built_from, n.library_file = file, n.has_library = true;
    n.library_key.clear();  // (the objects' key the build used is not known on the PC)
    return n;
}
Installed Installed::without_library() const {
    Installed n = *this;
    n.library_id.clear(), n.library_code_sha256.clear(), n.library_file = LibraryFile{}, n.has_library = false;
    n.library_key.clear();
    return n;
}

std::string installed_check(Installed* in) {
    auto blank = [](const std::string& s) { return Trim(s).empty(); };
    auto sha = [](std::string* s, const char* field, bool may_be_empty) -> std::string {
        if (s->empty() && may_be_empty) return "";
        if (!pcrel::is_sha256(Lower(*s))) return std::string("installed.json: ") + field + (s->empty() ? " is missing" : " is not a SHA-256");
        *s = Lower(*s);
        return "";
    };
    if (!variant_known(in->variant) && !AllOf(in->variant, kAlnum, 1, 24)) in->variant.clear();
    if (!in->has_library) in->library_key.clear();
    if (in->full_build_s < 0) in->full_build_s = 0;
    if (blank(in->edition)) return "installed.json: no edition";
    if (blank(in->mod_version)) return "installed.json: no mod_version";
    if (blank(in->set_name)) return "installed.json: no set_name";
    if (!region_known(in->region)) return "installed.json: region is not usa or eur";
    for (std::string e : {sha(&in->set_sha256, "set_sha256", false), sha(&in->code_sha256, "code_sha256", false),
                          sha(&in->mod_code_sha256, "mod_code_sha256", false),
                          sha(&in->library_code_sha256, "library_code_sha256", true)})
        if (!e.empty()) return e;
    if (in->has_library) {
        if (!pcrel::is_sha256(Lower(in->library_file.sha256))) return "installed.json: the library's hash is not a SHA-256";
        if (in->library_file.size <= 0) return "installed.json: the library's size is not a size";
        in->library_file.sha256 = Lower(in->library_file.sha256);
    }
    const bool none = in->library_id.empty();
    if (none != in->library_code_sha256.empty() || none != !in->has_library)
        return "installed.json: the library's id, its code's digest and its file go together";
    return "";
}

bool installed_parse(const std::string& json, Installed* out, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    Doc d(json);
    if (!d.ok()) return fail("installed.json is not a JSON object");
    int64_t format = 0;
    if (!d.integer(0, "format", &format) || format != kInstalledFormat) return fail("installed.json: format is not 2");
    Installed in;
    if (!d.boolean(0, "xx", &in.xx)) return fail("installed.json: no xx");
    if (d.has(0, "mh4g") && !d.boolean(0, "mh4g", &in.mh4g)) return fail("installed.json: mh4g is not true or false");
    std::string lib_sha;
    int64_t lib_size = 0, lib_time = 0;
    const bool has_sha = d.string(0, "library_sha256", &lib_sha), has_size = d.integer(0, "library_size", &lib_size),
               has_time = d.integer(0, "library_modified_ms", &lib_time);
    if (has_sha || has_size || has_time) {
        if (!has_sha || !has_size || !has_time) return fail("installed.json: the library file's hash, size and time go together");
        in.has_library = true;
        in.library_file = LibraryFile{lib_sha, lib_size, lib_time};
    }
    d.string(0, "edition", &in.edition);
    d.string(0, "mod_version", &in.mod_version);
    d.string(0, "set_name", &in.set_name);
    d.string(0, "set_sha256", &in.set_sha256);
    d.string(0, "code_sha256", &in.code_sha256);
    d.string(0, "mod_code_sha256", &in.mod_code_sha256);
    d.string(0, "library_id", &in.library_id);
    d.string(0, "library_code_sha256", &in.library_code_sha256);
    // the hints, read leniently: a broken one is never "not installed"
    std::string key;
    if (d.string(0, "library_key", &key) && AllOf(key, "0123456789abcdef", 8, 64)) in.library_key = key;
    int64_t seconds = 0;
    if (d.integer(0, "full_build_s", &seconds) && seconds > 0 && seconds < 30LL * 24 * 3600) in.full_build_s = seconds;
    std::string variant;
    if (d.string(0, "variant", &variant) && AllOf(variant, kAlnum, 1, 24)) in.variant = variant;
    // the game's region: none is the American game's (every record written before the European one was played); a region
    // that is not one of the two, or a region that is not a string, is no record of this program's (the mod made again)
    if (d.has(0, "region") && !d.string(0, "region", &in.region)) return fail("installed.json: region is not a string");
    const std::string why = installed_check(&in);
    if (!why.empty()) return fail(why);
    *out = in;
    return true;
}

const char* library_name(Library s) {
    switch (s) {
        case Library::none: return "none";
        case Library::unknown: return "unknown";
        case Library::other_tools: return "other_tools";
        case Library::other_mod: return "other_mod";
        case Library::good: return "good";
    }
    return "?";
}

Library library_state(const Installed* in, bool present, const std::string& on_disk_id, const std::string& wanted_id,
                      bool file_matches, const std::string* mod_code_now) {
    if (!present) return Library::none;
    if (in == nullptr || !in->has_library || !file_matches) return Library::unknown;
    if (on_disk_id.empty() || on_disk_id != wanted_id || in->library_id != wanted_id) return Library::other_tools;
    if (in->library_code_sha256 != in->mod_code_sha256) return Library::other_mod;
    // (the record can say the mod is the old one while the new one was put in place and its record was not written)
    if (mod_code_now != nullptr && *mod_code_now != in->library_code_sha256) return Library::other_mod;
    return Library::good;
}

bool library_file_of(const std::string& path, LibraryFile* out) {
    const int64_t size = SizeOf(path), time = ModifiedMs(path);
    std::string sha;
    if (size <= 0 || !pcrel::sha256_file(path, &sha)) return false;
    if (SizeOf(path) != size || ModifiedMs(path) != time) return false;  // (it changed while it was read)
    *out = LibraryFile{sha, size, time};
    return true;
}

bool library_matches(const LibraryFile& file, const std::string& path) {
    if (!IsFile(path) || SizeOf(path) != file.size) return false;
    if (ModifiedMs(path) == file.modified_ms) return true;
    std::string sha;
    return pcrel::sha256_file(path, &sha) && sha == file.sha256;
}

// ---- the plan ---------------------------------------------------------------------------------------------------

const char* step_name(Step s) {
    switch (s) {
        case Step::set: return "set";
        case Step::variant: return "variant";
        case Step::shared: return "shared";
        case Step::apply: return "apply";
    }
    return "?";
}
const char* refusal_name(Refusal r) {
    switch (r) {
        case Refusal::none: return "none";
        case Refusal::bad_tag: return "bad_tag";
        case Refusal::older: return "older";
        case Refusal::options: return "options";
        case Refusal::no_release: return "no_release";
        case Refusal::no_set: return "no_set";
        case Refusal::no_shared: return "no_shared";
    }
    return "?";
}

bool Plan::has(Step kind) const {
    for (const PlanStep& s : list)
        if (s.kind == kind) return true;
    return false;
}
int Plan::permille(size_t index, double fraction) const {
    if (index >= list.size()) return 1000;
    const double f = std::max(0.0, std::min(1.0, fraction));
    int64_t done = 0, all = 0;
    for (size_t i = 0; i < list.size(); i++) {
        all += list[i].weight_ms;
        if (i < index) done += list[i].weight_ms;
    }
    const double at = (done + list[index].weight_ms * f) / static_cast<double>(std::max<int64_t>(1, all));
    return std::min(999, std::max(0, static_cast<int>(1000 * at)));
}

namespace {
int64_t DownloadMs(int64_t bytes) { return std::max<int64_t>(1, bytes * 1000 / (kDownloadKibPerSecond * 1024)); }
}  // namespace

Plan plan_make(const PlanInput& in) {
    Plan plan;
    auto refused = [](Refusal r) {
        Plan p;
        p.status = Plan::refused;
        p.refusal = r;
        return p;
    };
    if (in.has_release && !pcrel::version_valid(in.latest_mod)) return refused(Refusal::bad_tag);
    if (in.installed && in.has_release && pcrel::version_newer(in.installed->mod_version, in.latest_mod) == 1) {
        if (in.force_mod || in.installed->xx != in.xx || in.installed->mh4g != in.mh4g || in.installed->variant != in.variant)
            return refused(Refusal::older);
        return plan;
    }
    if (in.installed && in.has_release && !in.variant.empty() && !in.variant_asset) return refused(Refusal::options);
    const std::string variant = !in.has_release && in.installed ? in.installed->variant
                                                               : variant_effective(in.variant, in.variant_asset != nullptr);
    const bool mod_needed = in.force_mod || in.installed == nullptr ||
                            (in.has_release && pcrel::version_update_to(in.latest_mod, in.installed->mod_version)) ||
                            in.installed->xx != in.xx || in.installed->mh4g != in.mh4g || in.installed->variant != variant;
    if (!mod_needed) return plan;
    if (!in.has_release) return refused(Refusal::no_release);
    if (in.set_asset == nullptr || (in.mh4g && in.variant_asset == nullptr)) return refused(Refusal::no_set);
    if (in.set_names_shared && in.shared_asset == nullptr) return refused(Refusal::no_shared);
    plan.status = Plan::steps;
    plan.mod_target = in.latest_mod;
    plan.xx = in.xx, plan.mh4g = in.mh4g;
    plan.variant = variant;
    plan.list.push_back(PlanStep{Step::set, *in.set_asset, DownloadMs(in.set_asset->size)});
    int64_t applied = in.set_asset->size;
    if (!variant.empty() || in.mh4g) {  // (the variant's set after the default's; with MH4G even the default has one)
        plan.list.push_back(PlanStep{Step::variant, *in.variant_asset, DownloadMs(in.variant_asset->size)});
        applied += in.variant_asset->size;
    }
    if (in.set_names_shared) {
        plan.list.push_back(PlanStep{Step::shared, *in.shared_asset, DownloadMs(in.shared_asset->size)});
        applied += in.shared_asset->size;
    }
    plan.list.push_back(PlanStep{Step::apply, pcrel::Asset{}, std::max<int64_t>(1, applied * 1000 / (kApplyKibPerSecond * 1024))});
    return plan;
}

// ---- the mod's code ---------------------------------------------------------------------------------------------

namespace {
constexpr const char* kRowsFile = "mod_settings_rows.json";

bool Walk(const fs::path& dir, const std::string& prefix, std::vector<std::string>* lines);
bool WalkOne(const fs::path& item, const std::string& rel, std::vector<std::string>* lines) {
    std::error_code ec;
    const fs::file_status st = fs::symlink_status(item, ec);
    if (ec) return false;
    if (fs::is_symlink(st)) {
        lines->push_back("link " + rel + " " + U(fs::read_symlink(item, ec)));
        return !ec;
    }
    if (fs::is_directory(st)) return Walk(item, rel + "/", lines);
    std::string sha;
    const std::string path = U(item);
    if (!pcrel::sha256_file(path, &sha)) return false;
    lines->push_back("file " + rel + " " + std::to_string(SizeOf(path)) + " " + sha);
    return true;
}
bool Walk(const fs::path& dir, const std::string& prefix, std::vector<std::string>* lines) {
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string rel = prefix + U(it->path().filename());
        const std::string low = Lower(rel);
        if (low == kRowsFile) continue;  // (the folder's own only)
        const bool code = !(low == "romfs" || low.rfind("romfs/", 0) == 0) || low == "romfs/packs" || low.rfind("romfs/packs/", 0) == 0;
        std::error_code e2;
        const fs::file_status st = fs::symlink_status(it->path(), e2);
        if (e2) return false;
        if (fs::is_symlink(st)) {
            if (code || low == "romfs") lines->push_back("link " + rel + " " + U(fs::read_symlink(it->path(), e2)));
        } else if (fs::is_directory(st)) {
            if (low == "romfs") {  // (romfs/: only its packs are code; the rest is the game's data)
                std::error_code e3;
                for (fs::directory_iterator k(it->path(), e3), kend; !e3 && k != kend; k.increment(e3))
                    if (Lower(U(k->path().filename())) == "packs" && !WalkOne(k->path(), rel + "/" + U(k->path().filename()), lines)) return false;
                if (e3) return false;
            } else if (code && !Walk(it->path(), rel + "/", lines)) {
                return false;
            }
        } else if (code && !WalkOne(it->path(), rel, lines)) {
            return false;
        }
    }
    return !ec;
}
}  // namespace

bool mod_code_digest(const std::string& mod_dir, std::string* hex) {
    if (!IsDir(mod_dir) || !IsFile(mod_dir + "/exefs/code.bin")) return false;
    std::vector<std::string> lines;
    if (!Walk(P(mod_dir), "", &lines)) return false;
    std::sort(lines.begin(), lines.end());
    std::string all;
    for (const std::string& l : lines) all += l + "\n";
    // (the digest of the lines, through the same SHA-256 as the files: a temporary-free route is the applier's own)
    Sha256 s;
    sha256_init(&s);
    sha256_update(&s, all.data(), all.size());
    uint8_t out[32];
    sha256_final(&s, out);
    *hex = Hex(out, 32);
    return true;
}

// ---- the swap ---------------------------------------------------------------------------------------------------

bool swap_recover(const Swap& s, Recovery* what) {
    if (what) *what = Recovery::nothing;
    const bool installed = Exists(s.installed), old = Exists(s.old);
    if (!installed && old) {
        if (!Move(s.old, s.installed)) return false;
        if (what) *what = Recovery::old_restored;
    } else if (installed && old) {
        DeleteTree(s.old);
        if (what) *what = Recovery::old_removed;
        return !Exists(s.old);
    }
    return true;
}
bool swap_begin(const Swap& s) {
    if (!swap_recover(s)) return false;
    DeleteTree(s.staging);
    MakeDirs(Parent(s.staging));
    return CreateDirectoryW(Wide(s.staging).c_str(), nullptr) != 0;
}
bool swap_commit(const Swap& s) {
    if (!IsDir(s.staging) || !swap_recover(s)) return false;
    const bool had = Exists(s.installed);
    if (had && !Move(s.installed, s.old)) return false;
    if (!Move(s.staging, s.installed)) {
        if (had) Move(s.old, s.installed);  // (else the next recover puts it back)
        return false;
    }
    DeleteTree(s.old);
    return true;
}
void swap_discard(const Swap& s) { DeleteTree(s.staging); }

// ---- the save's copy --------------------------------------------------------------------------------------------

namespace {
constexpr const char* kMarker = ".heavenfall-update-backup";
constexpr const char* kMagic = "heavenfall-update-backup 1";
constexpr const char* kPointer = "latest.txt";
constexpr const char* kZeros = "00000000000000000000000000000000";
const char* const kTitles[] = {"00126300", "00126100"};  // (the USA game's save title, Europe's: SaveFolder.TITLES)

std::string Sdmc(const std::string& root) { return root + "/sdmc/Nintendo 3DS/" + kZeros + "/" + kZeros; }
std::string DataDir(const std::string& root, const std::string& t) { return Sdmc(root) + "/title/00040000/" + t + "/data/00000001"; }
std::string MetaFile(const std::string& root, const std::string& t) {
    return Sdmc(root) + "/title/00040000/" + t + "/data/00000001.metadata";
}
std::string ExtDir(const std::string& root, const std::string& t) {
    return Sdmc(root) + "/extdata/00000000/" + (std::string(t) == "00126100" ? "00001261" : "00001263");
}
// SaveFolder.copySaveInto: false when there is no save to copy
bool CopySaveInto(const std::string& root, const std::string& keep, std::string* error) {
    bool any = false;
    for (const char* t : kTitles) {
        if (!IsDir(DataDir(root, t))) continue;
        if (!CopyTree(DataDir(root, t), keep + "/" + t + "/data", error)) return false;
        if (IsFile(MetaFile(root, t)) && !CopyFileChecked(MetaFile(root, t), keep + "/" + t + "/00000001.metadata", error)) return false;
        if (IsDir(ExtDir(root, t)) && !CopyTree(ExtDir(root, t), keep + "/" + t + "/extdata", error)) return false;
        any = true;
    }
    return any;
}
}  // namespace

std::string backup_clean(const std::string& version) {
    std::string out;
    bool run = false;
    for (char c : version) {
        const bool ok = std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-';
        if (ok) out += c, run = false;
        else if (!run) out += '_', run = true;
    }
    return out.empty() ? "unknown" : out;
}

std::string backup_expected(const std::string& dir) {
    std::string text;
    if (!ReadText(dir + "/" + kPointer, &text)) return "";
    const std::string name = Trim(text);
    if (name.empty() || name[0] == '.' || name.find_first_of("/\\:") != std::string::npos) return "";
    const std::string folder = dir + "/" + name;
    const DWORD a = GetFileAttributesW(Wide(folder).c_str());
    if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY) || (a & FILE_ATTRIBUTE_REPARSE_POINT)) return "";
    std::string marker;
    if (!ReadText(folder + "/" + kMarker, &marker)) return "";
    bool magic = false, named = false, first = true;
    size_t at = 0;
    while (at <= marker.size()) {
        const size_t end = std::min(marker.find('\n', at), marker.size());
        const std::string line = Trim(marker.substr(at, end - at));
        if (first) magic = line == kMagic, first = false;
        if (line == "folder=" + name) named = true;
        at = end + 1;
    }
    return magic && named ? folder : "";
}

static bool CoversSave(const fs::path& newer, const fs::path& old) {
    namespace disk = saves::disk;
    for (auto& f : disk::Children(old)) {
        auto next = newer/f.filename();
        if (disk::is_symlink(f) || disk::Type(f)!=disk::Type(next)) return false;
        if (disk::is_directory(f)) {
            if (!CoversSave(next,f)) return false;
        } else if (saves::extras::Numbered(saves::Utf(f.filename()))) {
            if (saves::Read(f)!=saves::Read(next)) return false;
        } else if (disk::file_size(f) && !disk::file_size(next)) return false;
    }
    return true;
}

std::string backup_make(const std::string& dir, const std::string& save_root, const std::string& mod_version,
                        const std::string& app_version, int64_t time_ms, std::string* error) {
    error->clear();
    const std::string previous = backup_expected(dir);
    if (!MakeDirs(dir)) {
        *error = "no folder " + dir;
        return "";
    }
    const std::string partial = dir + "/.partial-" + saves::Stamp();
    if (!MakeDirs(dir) || !CreateDirectoryW(Wide(partial).c_str(),nullptr)) {
        *error = "no folder " + partial;
        return "";
    }
    std::string why;
    const bool any = CopySaveInto(save_root, partial, &why);
    if (!why.empty() || !any) {
        DeleteTree(partial);
        *error = why;
        return "";
    }
    const time_t secs = static_cast<time_t>(time_ms / 1000);
    std::tm local{};
    localtime_s(&local, &secs);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M-%S", &local);
    const std::string base = std::string(stamp) + "_mod-" + backup_clean(mod_version) + "_app-" + backup_clean(app_version);
    std::string name = base;
    for (int n = 2; Exists(dir + "/" + name); n++) name = base + "-" + std::to_string(n);
    const std::string made = dir + "/" + name;
    const std::string marker = std::string(kMagic) + "\nfolder=" + name + "\nmod=" + mod_version + "\napp=" + app_version +
                               "\ntime=" + std::to_string(time_ms) + "\n";
    if (!WriteAtomic(partial + "/" + kMarker, marker) || !Move(partial, made)) {
        DeleteTree(partial);
        *error = "could not name " + made;
        return "";
    }
    if (!WriteAtomic(dir + "/" + kPointer, name)) {
        DeleteTree(made);
        *error = "could not write " + dir + "/" + kPointer;
        return "";
    }
    if (!previous.empty() && previous != made) try {
        if (saves::Store(P(save_root),{},{}).Sound() && CoversSave(P(made),P(previous))) DeleteTree(previous);
    } catch (...) {} // In doubt, keep both.
    return made;
}

// ---- the save when the game's region changes ---------------------------------------------------------------------

int dialog_choice(int pressed, int buttons, bool closable) {
    if (pressed >= 100 && pressed < 100 + buttons) return pressed - 100;
    return closable ? buttons - 1 : -1;
}

bool save_has_hunters(const std::string& save_root, const std::string& region) {
    if (save_root.empty() || !region_known(region)) return false;
    const std::string data = DataDir(save_root, region_save_title(region));
    for (const char* u : {"user1", "user2", "user3"})
        if (SizeOf(data + "/" + u) > 0) return true;
    return false;
}

namespace {
std::string RegionName(const std::string& region, bool es) {
    return region == kEur ? (es ? "europeo" : "European") : (es ? "americano" : "American");
}
// The copy before a move: both regions' save folders (title/00040000/<t>/data: the save and its .metadata) and extdata
// folders (extdata/00000000/<id>), under their paths in the SD card's Nintendo 3DS/<id0>/<id1>/ folder, in
// <dir>/<yyyy-MM-dd_HH-mm-ss>/ (Import save finds a save there as in an emulator's folder). Not under the whole
// sdmc/Nintendo 3DS/<id0>/<id1>/ path: its 84 characters would put a copy's files past Windows' 260 on many PCs. "" and
// `error` when it failed (nothing of it left)
std::string RegionCopy(const std::string& root, const std::string& dir, int64_t time_ms, std::string* error) {
    const time_t secs = static_cast<time_t>(time_ms / 1000);
    std::tm local{};
    localtime_s(&local, &secs);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M-%S", &local);
    const std::string partial = dir + "/.partial-" + saves::Stamp();
    if (!MakeDirs(dir) || !CreateDirectoryW(Wide(partial).c_str(),nullptr)) {
        *error = "could not make " + partial;
        return "";
    }
    for (const char* region : {kUsa, kEur}) {
        const std::string t = region_save_title(region), data = Parent(DataDir(root, t)), ext = ExtDir(root, t);
        if (IsDir(data) && !CopyTree(data, partial + "/title/00040000/" + t + "/data", error)) break;
        if (IsDir(ext) && !CopyTree(ext, partial + "/extdata/00000000/" + region_extdata(region), error)) break;
    }
    std::string name = stamp;
    for (int n = 2; error->empty() && Exists(dir + "/" + name); n++) name = std::string(stamp) + "-" + std::to_string(n);
    if (!error->empty() || !Move(partial, dir + "/" + name)) {
        if (error->empty()) *error = "could not name " + dir + "/" + name;
        DeleteTree(partial);
        return "";
    }
    return dir + "/" + name;
}
}  // namespace

SaveMoveResult save_move_for_region(const std::string& root, const std::string& region_backups, const std::string& from,
                                    const std::string& to, int64_t time_ms) {
    SaveMoveResult r;
    const std::string what = "the save, from the " + std::string(region_known(from) ? from : "?") + " game to the " +
                             (region_known(to) ? to : "?") + " one: ";
    if (from == to || !region_known(from) || !region_known(to) || root.empty()) {
        r.line = what + "nothing to do (no change of region)";
        return r;
    }
    if (!save_has_hunters(root, from)) {
        r.line = what + "nothing to move (the " + from + " game has no save with hunters)";
        return r;
    }
    if (save_has_hunters(root, to)) {
        r.what = SaveMove::both_kept;
        r.line = what + "nothing moved: both games have a save with hunters, each keeps its own";
        return r;
    }
    // 1. the copy, first
    std::string error;
    r.backup = RegionCopy(root, region_backups, time_ms, &error);
    if (r.backup.empty()) {
        r.what = SaveMove::failed;
        r.line = what + "not moved: the copy could not be made (" + error + ")";
        return r;
    }
    // 2. the moves: what is in `to`'s places is set aside (the copy has it too), `from`'s save and extdata go there; any step
    // that fails puts back everything done before it
    const std::string tf = region_save_title(from), tt = region_save_title(to);
    std::vector<std::pair<std::string, std::string>> aside, moved;  // (the place, where it went)
    auto set_aside = [&](const std::string& place) {
        if (!Exists(place)) return true;
        std::string away = place + ".region-replaced";
        for (int n = 2; Exists(away); n++) away = place + ".region-replaced-" + std::to_string(n);
        if (!Move(place, away)) return false;
        aside.emplace_back(place, away);
        return true;
    };
    auto move_one = [&](const std::string& a, const std::string& b) {
        if (!Exists(a)) return true;
        MakeDirs(Parent(b));
        if (!Move(a, b)) return false;
        moved.emplace_back(a, b);
        return true;
    };
    // each place moves only when `from` still has it: what a move cut short (a start ended between two steps) already took
    // to `to` stays there. The extdata first and the save's folder last, so that until the last step `from` still has its
    // hunters and the next start finishes the move (Heavenfall's docs/bugs.md B509)
    auto relocate = [&](const std::string& a, const std::string& b) { return !Exists(a) || (set_aside(b) && move_one(a, b)); };
    const bool ok = relocate(ExtDir(root, tf), ExtDir(root, tt)) && relocate(MetaFile(root, tf), MetaFile(root, tt)) &&
                    relocate(DataDir(root, tf), DataDir(root, tt));
    if (!ok) {
        const DWORD code = GetLastError();
        bool back = true;
        for (auto it = moved.rbegin(); it != moved.rend(); ++it) back = Move(it->second, it->first) && back;
        for (auto it = aside.rbegin(); it != aside.rend(); ++it) back = Move(it->second, it->first) && back;
        r.what = back ? SaveMove::failed : SaveMove::failed_split;
        r.line = what + "not moved: a folder could not be moved (error " + std::to_string(code) + "); " +
                 (back ? "everything put back" : "NOT everything could be put back") + ", the copy in " + r.backup;
        return r;
    }
    for (const auto& a : aside) DeleteTree(a.second);  // (each is in the copy)
    r.what = SaveMove::moved;
    r.line = what + "moved, the copy of both first in " + r.backup;
    return r;
}

std::string save_move_notice(SaveMove what, const std::string& to, bool es) {
    const std::string game = RegionName(to, es), other = RegionName(to == kEur ? kUsa : kEur, es);
    switch (what) {
        case SaveMove::moved:
            return es ? "Tu partida pasó al juego " + game + " (hay una copia en save_backups/region)."
                      : "Your save moved to the " + game + " game (a copy is in save_backups/region).";
        case SaveMove::both_kept:
            return T(es, "Each game keeps its own save; System, Your game, Import brings one into the other.",
                     "Cada juego conserva su partida; Sistema, Tu partida, Importar lleva una al otro.");
        case SaveMove::failed:
            return es ? "No se pudo pasar tu partida al juego " + game + ": sigue en el juego " + other +
                            ". Sistema, Tu partida, Importar la lleva."
                      : "Your save could not be moved to the " + game + " game: it stays with the " + other +
                            " one. System, Your game, Import brings it.";
        case SaveMove::failed_split:
            return es ? "No se pudo pasar tu partida al juego " + game + " ni dejarla entera donde estaba: hay una copia de las dos en "
                        "save_backups/region. Sistema, Tu partida, Importar la lleva."
                      : "Your save could not be moved to the " + game + " game, nor all put back: a copy of both is in "
                        "save_backups/region. System, Your game, Import brings it.";
        case SaveMove::nothing: break;
    }
    return "";
}

// ---- the flag files ---------------------------------------------------------------------------------------------

namespace {
std::array<uint8_t, 16> FlagBytes(const char* magic, int word, int last) {
    std::array<uint8_t, 16> out{};
    for (int i = 0; i < 4; i++) out[i] = static_cast<uint8_t>(magic[i]);
    out[4] = 1;                              // the version, a little-endian word
    out[8] = static_cast<uint8_t>(word);     // the value (the low byte of its word: the game reads no more)
    out[12] = static_cast<uint8_t>(last);    // the last word (hfcheat's is 0)
    return out;
}
bool PutBytes(const std::string& path, const std::array<uint8_t, 16>& data) {
    std::FILE* f = _wfopen(Wide(path).c_str(), L"wb");
    if (f == nullptr) return false;
    bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size() && std::fflush(f) == 0 && _commit(_fileno(f)) == 0;
    return std::fclose(f) == 0 && ok;
}
}  // namespace

std::array<uint8_t, 16> cheat_bytes(bool allowed) { return FlagBytes("HFCH", allowed ? 1 : 0, 0); }
std::array<uint8_t, 16> option_bytes(const hfopt::Options& o) {
    const int off = (o.layered_gear ? 0 : 0x01) | (o.jukebox ? 0 : 0x02) | (o.layered_by_rank ? 0 : 0x04) |
                    (o.rare_exchange ? 0 : 0x08) | (o.jukebox_xx ? 0 : 0x10) | (o.quality_of_life ? 0 : 0x20) |
                    (o.scene_skip ? 0 : 0x80);
    return FlagBytes("HFOP", off, o.skip_intro ? 0x01 : 0);
}
std::string extdata_id_of_title(unsigned long long title) {
    if (title == 0) return "";
    char id[16];
    std::snprintf(id, sizeof id, "%08llx", (title >> 8) & 0xFFFFFFFFULL);
    return id;
}
int write_flags(const std::string& save_root, const hfopt::Options& o, const std::string& seed_id) {
    if (save_root.empty()) return 0;
    int written = 0;
    for (const char* id : {"00001263", "00001261"}) {
        const std::string extdata = Sdmc(save_root) + "/extdata/00000000/" + id;
        const std::string seed = extdata + "/hf_seed";
        std::string into = extdata + "/user";
        if (!IsDir(into)) {
            if (seed_id != id) continue;
            into = seed;  // (the game has not made its extdata yet: the service copies this folder into user/ as it does)
            MakeDirs(seed);
        } else {
            DeleteTree(seed);  // (a seed left behind by a session that never made the extdata: the game has it now)
        }
        const bool cheat = PutBytes(into + "/hfcheat", cheat_bytes(o.cheats));
        const bool option = PutBytes(into + "/hfoption", option_bytes(o));
        if (cheat && option) written++;
    }
    return written;
}

// ---- the places -------------------------------------------------------------------------------------------------

Places places_of(const std::string& home, const std::string& user, const std::string& save_root,
                 const std::string& save_backups) {
    Places p;
    p.home = home;
    p.dir = home + "/heavenfall";
    p.mods = user + "/load/mods";
    p.mod = p.mods + "/" + kModName;
    p.staging = p.mods + "/.heavenfall-staging";
    p.old = p.mods + "/.heavenfall-old";
    p.save_root = save_root;
    p.backups = save_backups + "/update";
    p.region_backups = save_backups + "/region";
    return p;
}
void use_places(const Places& p) {
    MakeDirs(p.dir);
    hfopt::files_dir() = p.dir;
    hfopt::installed_dir() = p.dir;
}
namespace {
// The one line of a file that names a game of the player's
std::string PathIn(const std::string& file) {
    std::string text;
    if (!ReadText(file, &text, 8192)) return "";
    const size_t end = text.find_first_of("\r\n");
    return Trim(end == std::string::npos ? text : text.substr(0, end));
}
bool SetPathIn(const std::string& dir, const std::string& file, const std::string& path) {
    if (path.empty()) return !Exists(file) || DeleteFileW(Wide(file).c_str()) != 0;
    return MakeDirs(dir) && WriteAtomic(file, path + "\n");
}
}  // namespace
std::string xx_path_in(const std::string& dir) { return PathIn(dir + "/xx_path.txt"); }
bool set_xx_path_in(const std::string& dir, const std::string& path) { return SetPathIn(dir, dir + "/xx_path.txt", path); }
std::string mh4g_path_in(const std::string& dir) { return PathIn(dir + "/mh4g_path.txt"); }
bool set_mh4g_path_in(const std::string& dir, const std::string& path) { return SetPathIn(dir, dir + "/mh4g_path.txt", path); }
std::string xx_path(const Places& p) { return xx_path_in(p.dir); }
bool set_xx_path(const Places& p, const std::string& path) { return set_xx_path_in(p.dir, path); }

// ---- one program at a time ---------------------------------------------------------------------------------------

bool RunLock::take(const std::string& dir, int wait_ms) {
    release();
    MakeDirs(dir);
    const std::string file8 = dir + "/.running";
    const std::wstring file = Wide(file8);
    const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(wait_ms > 0 ? wait_ms : 0);
    int unclear = 0;
    for (;;) {
        // (no sharing at all and deleted when closed: Windows frees it when the process ends, however it ends)
        HANDLE h = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            handle_ = h;
            return true;
        }
        const DWORD error = GetLastError();
        // held by another: a sharing violation, or the file is there and refuses us. Anything else (a folder that cannot be
        // written) leaves no lock to take: go on without one rather than keep the program from playing
        const bool held_by_other = error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION || (error == ERROR_ACCESS_DENIED && Exists(file8));
        if (!held_by_other && ++unclear >= 5) return true;
        if (GetTickCount64() >= deadline && held_by_other) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(held_by_other ? 100 : 40));
    }
}
void RunLock::release() {
    if (handle_ != nullptr) CloseHandle(static_cast<HANDLE>(handle_));
    handle_ = nullptr;
}
bool cli_language(bool program_es) {
    char v[16];
    const DWORD n = GetEnvironmentVariableA("MH4UHF_LANG", v, sizeof v);
    if (n == 0 || n >= sizeof v) return program_es;
    const std::string lang = Lower(std::string(v, n));
    return lang == "es" ? true : lang == "en" ? false : program_es;
}
std::string running_text(bool es) {
    return T(es, "MH4U Heavenfall PC is open (or is making its mod): close it first, then try again.",
             "MH4U Heavenfall PC está abierto (o está creando su mod): ciérralo primero y vuelve a intentarlo.");
}
std::string needs_newer_program_text(bool es) {
    return T(es, "This mod needs a newer version of the program: open MH4UHeavenfallPC.exe once (it updates itself), then try again",
             "Este mod necesita una versión más nueva del programa: abre MH4UHeavenfallPC.exe una vez (se actualiza solo) y vuelve a intentarlo");
}
bool sync_may_touch(const std::string& name) {
    return !name.empty() && name[0] != '.' && name.find('/') == std::string::npos && name.find('\\') == std::string::npos &&
           Lower(name) != Lower(kModName);
}
const wchar_t* log_rotate(const std::string& home, bool append) {
    const std::wstring log = Wide(home + "/log.txt"), prev = Wide(home + "/log_prev.txt"), prev2 = Wide(home + "/log_prev2.txt");
    if (append && IsFile(home + "/log.txt")) return L"a";
    MoveFileExW(prev.c_str(), prev2.c_str(), MOVEFILE_REPLACE_EXISTING);
    MoveFileExW(log.c_str(), prev.c_str(), MOVEFILE_REPLACE_EXISTING);
    return L"w";
}
const wchar_t* log_open(const std::string& home, bool append) {
    const wchar_t* mode = log_rotate(home, append);
    if (_wfreopen(Wide(home + "/log.txt").c_str(), mode, stderr) == nullptr) return nullptr;
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    SetStdHandle(STD_ERROR_HANDLE, reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(stderr))));
    // (started from the desktop the program has no descriptor 2, and stderr got 3: every crash's report was lost, B904)
    if (_fileno(stderr) != 2) _dup2(_fileno(stderr), 2);
    return mode;
}
bool keep_mod_on(const std::string& mods_dir) {
    const std::string file = mods_dir + "/load_order.txt";
    std::string text;
    if (!ReadText(file, &text)) return true;  // (no list: every mod is on)
    std::string out;
    bool changed = false;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        const std::string t = Trim(line);
        if (t.rfind("# off:", 0) == 0 && Lower(Trim(t.substr(6))) == "heavenfall") line = Trim(t.substr(6)), changed = true;
        out += line;
        if (end < text.size()) out += "\n";
        at = end + 1;
    }
    return !changed || WriteAtomic(file, out);
}
bool read_installed(const Places& p, Installed* out) {
    std::string text;
    return ReadText(p.installed_file(), &text) && installed_parse(text, out);
}
bool write_installed(const Places& p, const Installed& in) { return MakeDirs(p.dir) && WriteAtomic(p.installed_file(), in.to_json()); }
std::string installed_region_in(const std::string& dir) {
    std::string text;
    Installed in;
    return !dir.empty() && ReadText(dir + "/installed.json", &text) && installed_parse(text, &in) ? in.region : "";
}
std::string take_region_notice(const Places& p, bool es) {
    std::string text;
    if (!ReadText(p.region_notice_file(), &text, 256)) return "";
    DeleteFileW(Wide(p.region_notice_file()).c_str());
    const std::string line = Trim(text);
    const size_t space = line.find(' ');
    const std::string word = line.substr(0, space), region = space == std::string::npos ? "" : Trim(line.substr(space + 1));
    if (!region_known(region)) return "";
    const SaveMove what = word == "moved" ? SaveMove::moved : word == "both_kept" ? SaveMove::both_kept
                        : word == "failed" ? SaveMove::failed : word == "failed_split" ? SaveMove::failed_split : SaveMove::nothing;
    return save_move_notice(what, region, es);
}

// ---- the applier's codes in words ------------------------------------------------------------------------------

namespace {
enum class Fail {
    cancelled, needs_newer_app, set_damaged, set_not_for_app, game_encrypted, game_region, game_not_mh4u, game_damaged,
    game_different, update_missing, update_encrypted, update_not_update, update_other, xx_needed, xx_encrypted, xx_not_xx,
    xx_damaged, mh4g_needed, mh4g_encrypted, mh4g_not_mh4g, mh4g_damaged, shared_bad, output_differs, read_failed, write_failed, no_space, no_memory, swap_failed, internal
};
Fail FailureOf(int code, int stage) {
    switch (code) {
        case TITLE_E_CANCEL: return Fail::cancelled;
        case HF_E_NEWER: return Fail::needs_newer_app;
        case HF_E_NOT_ANDROID: return Fail::set_not_for_app;
        case HF_E_INCOMPLETE: case TITLE_E_PATH: case TITLE_E_SIZE: case TITLE_E_BASE: return Fail::set_damaged;
        case HF_E_NO_XX: return Fail::xx_needed;
        case HF_E_NO_OTHER: return Fail::mh4g_needed;
        case HF_E_MH4U_AS_OTHER: return Fail::mh4g_not_mh4g;
        case HF_E_MH4G_AS_GAME: return Fail::game_not_mh4u;
        case HF_E_NO_SHARED: return Fail::shared_bad;
        case HF_E_READ: case TITLE_E_IO: return Fail::read_failed;
        case HF_E_WRITE: return Fail::write_failed;
        case HF_E_SPACE: return Fail::no_space;
        case TITLE_E_MEM: return Fail::no_memory;
        case TITLE_E_NO_UPDATE: return Fail::update_missing;
        case TITLE_E_NOT_UPDATE: return Fail::update_not_update;
        case TITLE_E_OTHER_UPDATE: return Fail::update_other;
        case TITLE_E_ENCRYPTED:
            return stage == HF_STAGE_GAME ? Fail::game_encrypted : stage == HF_STAGE_UPDATE ? Fail::update_encrypted
                 : stage == HF_STAGE_XX ? Fail::xx_encrypted : stage == HF_STAGE_OTHER ? Fail::mh4g_encrypted : Fail::internal;
        case TITLE_E_GAME:
            return stage == HF_STAGE_GAME ? Fail::game_region : stage == HF_STAGE_XX ? Fail::xx_not_xx
                 : stage == HF_STAGE_OTHER ? Fail::mh4g_not_mh4g : Fail::internal;
        case TITLE_E_FORMAT:
            switch (stage) {
                case HF_STAGE_SET: return Fail::set_damaged;
                case HF_STAGE_GAME: return Fail::game_not_mh4u;
                case HF_STAGE_UPDATE: return Fail::update_not_update;
                case HF_STAGE_XX: return Fail::xx_not_xx;
                case HF_STAGE_OTHER: return Fail::mh4g_not_mh4g;
                case HF_STAGE_SHARED: return Fail::shared_bad;
                default: return Fail::internal;
            }
        case TITLE_E_HASH:
            switch (stage) {
                case HF_STAGE_GAME: return Fail::game_different;
                case HF_STAGE_UPDATE: return Fail::update_other;
                case HF_STAGE_XX: return Fail::xx_not_xx;
                case HF_STAGE_OTHER: return Fail::mh4g_not_mh4g;
                case HF_STAGE_SHARED: return Fail::shared_bad;
                case HF_STAGE_WRITE: return Fail::output_differs;
                default: return Fail::internal;
            }
        case TITLE_E_DAMAGED:
            return stage == HF_STAGE_GAME ? Fail::game_damaged : stage == HF_STAGE_XX ? Fail::xx_damaged
                 : stage == HF_STAGE_OTHER ? Fail::mh4g_damaged : Fail::internal;
        default: return Fail::internal;
    }
}
std::string FailText(Fail f, int code, bool es) {
    switch (f) {
        case Fail::cancelled: return T(es, "Making the mod was cancelled", "Se canceló la creación del mod");
        case Fail::needs_newer_app:
            return T(es, "This mod needs a newer version of the program", "Este mod necesita una versión más nueva del programa");
        case Fail::set_damaged: return T(es, "The mod's file is damaged", "El archivo del mod está dañado");
        case Fail::set_not_for_app: return T(es, "This mod is not made for this program", "Este mod no es para este programa");
        case Fail::game_encrypted: return T(es, "Your copy of the game is encrypted", "Tu copia del juego está cifrada");
        case Fail::game_region:
            return T(es, "This copy of the game is not of the region this mod was made for", "Esta copia del juego no es de la región para la que se hizo este mod");
        case Fail::game_not_mh4u: return T(es, "This is not Monster Hunter 4 Ultimate", "Esto no es Monster Hunter 4 Ultimate");
        case Fail::game_damaged: return T(es, "Your copy of the game is damaged", "Tu copia del juego está dañada");
        case Fail::game_different:
            return T(es, "Your copy of the game is not the one this mod was made for",
                     "Tu copia del juego no es la que se usó para hacer este mod");
        case Fail::update_missing: return T(es, "The game's update was not found", "No se encontró la actualización del juego");
        case Fail::update_encrypted: return T(es, "Your copy of the update is encrypted", "Tu copia de la actualización está cifrada");
        case Fail::update_not_update: return T(es, "This is not the game's update", "Esta no es la actualización del juego");
        case Fail::update_other:
            return T(es, "This is not the update this mod was made with", "Esta no es la actualización con la que se hizo este mod");
        case Fail::xx_needed: return T(es, "This mod needs MH XX", "Este mod necesita MH XX");
        case Fail::xx_encrypted: return T(es, "Your copy of MH XX is encrypted", "Tu copia de MH XX está cifrada");
        case Fail::xx_not_xx: return T(es, "This copy of MH XX cannot be used", "Esta copia de MH XX no se puede usar");
        case Fail::xx_damaged: return T(es, "Your copy of MH XX is damaged", "Tu copia de MH XX está dañada");
        case Fail::mh4g_needed: return T(es, "This mod needs Monster Hunter 4G", "Este mod necesita Monster Hunter 4G");
        case Fail::mh4g_encrypted: return T(es, "Your copy of Monster Hunter 4G is encrypted", "Tu copia de Monster Hunter 4G está cifrada");
        case Fail::mh4g_not_mh4g:
            return T(es, "This is not Monster Hunter 4G 1.2 (Rev 1), decrypted", "Esto no es Monster Hunter 4G 1.2 (Rev 1), descifrado");
        case Fail::mh4g_damaged: return T(es, "Your copy of Monster Hunter 4G is damaged", "Tu copia de Monster Hunter 4G está dañada");
        case Fail::shared_bad: return T(es, "A file the mod needs is damaged or missing", "Un archivo que el mod necesita está dañado o falta");
        case Fail::output_differs: return T(es, "The mod did not come out as it should", "El mod no salió como debía");
        case Fail::read_failed: return T(es, "A file could not be read", "No se pudo leer un archivo");
        case Fail::write_failed: return T(es, "The mod's files could not be written", "No se pudieron escribir los archivos del mod");
        case Fail::no_space: return T(es, "There is not enough space to make the mod", "No hay espacio suficiente para crear el mod");
        case Fail::no_memory: return T(es, "There is not enough memory to make the mod", "No hay memoria suficiente para crear el mod");
        case Fail::swap_failed: return T(es, "The new mod could not be put in place", "No se pudo poner el mod nuevo en su sitio");
        case Fail::internal: break;
    }
    return std::string(T(es, "Making the mod failed (code ", "Falló la creación del mod (código ")) + std::to_string(code) + ")";
}
}  // namespace

std::string apply_failure(int code, int stage, bool es) { return FailText(FailureOf(code, stage), code, es); }

// ---- the update -------------------------------------------------------------------------------------------------

const char* result_name(Result r) {
    switch (r) {
        case Result::up_to_date: return "up_to_date";
        case Result::updated: return "updated";
        case Result::failed: return "failed";
        case Result::cancelled: return "cancelled";
    }
    return "?";
}

namespace {

std::string StepLine(Step s, bool es) {
    switch (s) {
        case Step::set: return T(es, "Downloading the mod", "Descargando el mod");
        case Step::variant: return T(es, "Downloading the version for your options", "Descargando la versión para tus opciones");
        case Step::shared: return T(es, "Downloading the shared files", "Descargando los archivos compartidos");
        case Step::apply: return T(es, "Making the mod", "Creando el mod");
    }
    return "";
}
std::string RefusalLine(Refusal r, bool es) {
    switch (r) {
        case Refusal::bad_tag: return T(es, "The release's version is not valid", "El número de versión no es válido");
        case Refusal::older: return T(es, "Only an older version is available. Your installed version stays in place.",
                                      "Solo hay una versión anterior. Se conserva la versión instalada.");
        case Refusal::options: return T(es, "This release lacks the files for your options. Your mod stays as it is.",
                                        "A esta versión le faltan archivos para tus opciones. Se conserva tu mod.");
        case Refusal::no_release: return T(es, "There is no release to update to yet", "Todavía no hay ninguna versión a la que actualizar");
        case Refusal::no_set: return T(es, "This release has no mod for your game", "Esta versión no trae un mod para tu juego");
        case Refusal::no_shared: return T(es, "This release lacks a file the mod needs", "A esta versión le falta un archivo que el mod necesita");
        case Refusal::none: break;
    }
    return "";
}
// A download's or the release's failure (UpdateFailure.java's network part)
std::string NetworkLine(pcrel::Failure f, const std::string& detail, bool es) {
    switch (f) {
        case pcrel::Failure::network: return T(es, "The connection failed or was cut", "Se cayó o se cortó la conexión");
        case pcrel::Failure::server: {
            std::string code;
            for (char c : detail)
                if (std::isdigit(static_cast<unsigned char>(c))) code += c;
                else if (!code.empty()) break;
            return std::string(T(es, "GitHub answered with error ", "GitHub respondió con el error ")) + (code.empty() ? "?" : code);
        }
        case pcrel::Failure::untrusted_address:
            return T(es, "The download address is not one Heavenfall trusts", "La dirección de la descarga no es una de las que Heavenfall admite");
        case pcrel::Failure::bad_size:
            return T(es, "The downloaded file is not the size the release states", "El archivo descargado no tiene el tamaño que indica la versión");
        case pcrel::Failure::bad_digest:
            return T(es, "The downloaded file does not match its checksum", "El archivo descargado no coincide con su suma de control");
        case pcrel::Failure::no_space:
            return T(es, "There is not enough free space to download the file", "No hay espacio libre suficiente para descargar el archivo");
        case pcrel::Failure::cannot_write: return T(es, "The file could not be saved on this PC", "No se pudo guardar el archivo en este PC");
        case pcrel::Failure::cancelled: return T(es, "The update was cancelled", "Se canceló la actualización");
        case pcrel::Failure::none: break;
    }
    return T(es, "The update stopped because of an unexpected error", "La actualización se detuvo por un error inesperado");
}

struct ApplyCtx {
    Report* report;
    const Plan* plan;
    size_t index;
    const std::atomic<bool>* cancel;
    int last = -1;
};
int ApplyProgress(void* p, uint64_t done, uint64_t total) {
    auto* c = static_cast<ApplyCtx*>(p);
    const int now = c->plan->permille(c->index, total == 0 ? 0.0 : static_cast<double>(done) / static_cast<double>(total));
    if (now != c->last) c->report->progress(now), c->last = now;
    return Cancelled(c->cancel) ? 1 : 0;
}

// The applier's out_dir is a narrow name its C opens with the narrow calls: UTF-8 under the program's manifest
// (activeCodePage), else (a Windows before 1903) the folder's short name when its name is not plain ASCII
std::string NarrowDir(const std::string& dir) {
    bool ascii = true;
    for (unsigned char c : dir) ascii = ascii && c < 0x80;
    if (ascii || GetACP() == CP_UTF8) return dir;
    wchar_t buf[MAX_PATH];
    const DWORD n = GetShortPathNameW(Wide(dir).c_str(), buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return dir;
    std::string s;
    for (DWORD i = 0; i < n; i++) s += buf[i] < 0x80 ? static_cast<char>(buf[i]) : '?';
    return s.find('?') == std::string::npos ? s : dir;
}

struct Made {
    std::string code_sha256, mod_code_sha256;
    unsigned files = 0;
    uint64_t bytes = 0;
};
struct Failed {
    std::string line, detail;
    bool cancelled = false;
    bool newer = false;  // the set needs a newer program
};

// ModBuilder.apply: the sources opened, the staging folder, the applier, the staged mod checked, its code's digest,
// the swap. Nothing of the installed mod changes unless all of it went right.
bool Apply(const Request& rq, const Plan& plan, size_t index, const std::string& set, const std::string& variant,
           const std::string& shared, Report& report, const std::atomic<bool>* cancel, Made* made, Failed* failed) {
    const bool es = rq.es;
    const Places& p = rq.places;
    std::vector<int> open;
    auto close_all = [&] {
        for (int fd : open) _close(fd);
        open.clear();
    };
    auto fail = [&](const std::string& line, const std::string& detail) {
        close_all();
        failed->line = line, failed->detail = detail;
        return false;
    };
    auto input = [&](const std::string& path, int stage, int* fd) {
        *fd = _wopen(Wide(path).c_str(), _O_RDONLY | _O_BINARY);
        if (*fd < 0) return false;
        open.push_back(*fd);
        (void)stage;
        return true;
    };
    int set_fd = -1, game_fd = -1, update_fd = -1, xx_fd = -1, mh4g_fd = -1, shared_fd = -1, variant_fd = -1;
    if (!input(set, HF_STAGE_SET, &set_fd)) return fail(apply_failure(HF_E_READ, HF_STAGE_SET, es), "cannot open " + set);
    if (rq.base.empty() || !input(rq.base, HF_STAGE_GAME, &game_fd))
        return fail(apply_failure(HF_E_READ, HF_STAGE_GAME, es), "cannot open the game " + rq.base);
    if (rq.update.empty() || !input(rq.update, HF_STAGE_UPDATE, &update_fd))
        return fail(apply_failure(rq.update.empty() ? static_cast<int>(TITLE_E_NO_UPDATE) : static_cast<int>(HF_E_READ), HF_STAGE_UPDATE, es),
                    "cannot open the update " + rq.update);
    if (plan.xx && !IsFile(rq.xx))  // (moved or deleted since it was given: the player is told which file)
        return fail(T(es, "MH XX was not found: ", "No se encontró MH XX: ") + rq.xx, "no MH XX at " + rq.xx);
    if (plan.xx && !input(rq.xx, HF_STAGE_XX, &xx_fd)) return fail(apply_failure(HF_E_READ, HF_STAGE_XX, es), "cannot open MH XX " + rq.xx);
    if (plan.mh4g && !IsFile(rq.mh4g))
        return fail(T(es, "Monster Hunter 4G was not found: ", "No se encontró Monster Hunter 4G: ") + rq.mh4g, "no MH4G at " + rq.mh4g);
    if (plan.mh4g && !input(rq.mh4g, HF_STAGE_OTHER, &mh4g_fd))
        return fail(apply_failure(HF_E_READ, HF_STAGE_OTHER, es), "cannot open MH4G " + rq.mh4g);
    if (!shared.empty() && !input(shared, HF_STAGE_SHARED, &shared_fd))
        return fail(apply_failure(HF_E_READ, HF_STAGE_SHARED, es), "cannot open " + shared);
    if (!variant.empty() && !input(variant, HF_STAGE_SET, &variant_fd))
        return fail(apply_failure(HF_E_READ, HF_STAGE_SET, es), "cannot open " + variant);
    const Swap swap = p.swap();
    if (!swap_begin(swap)) return fail(FailText(Fail::write_failed, 0, es), "cannot make " + swap.staging);
    ApplyCtx ctx{&report, &plan, index, cancel};
    const std::string out_dir = NarrowDir(swap.staging);
    HfApplyArgs a{};
    a.set_fd = set_fd, a.game_fd = game_fd, a.update_fd = update_fd, a.xx_fd = xx_fd, a.other_fd = mh4g_fd, a.shared_fd = shared_fd;
    a.has_variant = variant_fd >= 0 ? 1 : 0, a.variant_fd = variant_fd;
    a.out_dir = out_dir.c_str();
    a.verify_sources = 1;
    a.progress = ApplyProgress;
    a.progress_ctx = &ctx;
    HfResult res{};
    hf_apply(&a, &res);
    close_all();
    auto discard = [&](const std::string& line, const std::string& detail) {
        swap_discard(swap);
        failed->line = line, failed->detail = detail;
        return false;
    };
    if (res.rc != 0) {
        failed->cancelled = res.rc == TITLE_E_CANCEL;
        failed->newer = res.rc == HF_E_NEWER;
        char where[400];
        std::snprintf(where, sizeof where, "%s (code %d, stage %d, errno %d, at %s)", hf_error_text(res.rc), res.rc, res.stage,
                      res.err, res.path);
        return discard(apply_failure(res.rc, res.stage, es), where);
    }
    if (Cancelled(cancel)) {
        failed->cancelled = true;
        return discard(FailText(Fail::cancelled, 0, es), "cancelled");
    }
    // (ModBuilder.checkStaged: the executable and the exheader made, the executable the one the applier hashed)
    const std::string code = swap.staging + "/exefs/code.bin", exheader = swap.staging + "/exheader.bin";
    std::string sha;
    if (!res.has_code_sha256 || !IsFile(code) || SizeOf(exheader) <= 0)
        return discard(FailText(Fail::output_differs, 0, es), "no exefs/code.bin or exheader.bin made");
    if (!pcrel::sha256_file(code, &sha)) return discard(FailText(Fail::read_failed, 0, es), "cannot read " + code);
    if (sha != Hex(res.code_sha256, 32)) return discard(FailText(Fail::output_differs, 0, es), "code.bin is not what was written");
    std::string mod_code;
    if (!mod_code_digest(swap.staging, &mod_code)) return discard(FailText(Fail::read_failed, 0, es), "the mod's code could not be read");
    if (!swap_commit(swap)) return discard(FailText(Fail::swap_failed, 0, es), "the swap into " + swap.installed + " failed");
    made->code_sha256 = sha, made->mod_code_sha256 = mod_code, made->files = res.files, made->bytes = res.bytes;
    return true;
}

}  // namespace

Outcome update(const Request& rq, Report& report, const std::atomic<bool>* cancel) {
    Outcome out;
    const bool es = rq.es;
    const Places& p = rq.places;
    const Edition* ed = rq.edition != nullptr ? rq.edition : editions().list.empty() ? nullptr : &editions().list[0];
    const std::string region = region_known(rq.region) ? rq.region : kUsa;  // (the game folder's game: its sets)
    auto finish = [&](Result r, const std::string& line, const std::string& detail) {
        out.result = r, out.error = line, out.detail = detail;
        Installed now;
        std::string code;
        out.installed = read_installed(p, &now) && mod_code_digest(p.mod, &code);
        out.installed_region = out.installed ? now.region : "";
        out.wrong_region = out.installed && now.region != region;
        report.log("update: " + std::string(result_name(r)) + (detail.empty() ? "" : ": " + detail) +
                   (out.wrong_region ? " (the mod in place is for the " + now.region + " game: it does not play)" : ""));
        if (r == Result::failed || r == Result::cancelled) report.stage(r == Result::failed ? "failed" : "cancelled", line);
        return out;
    };
    if (ed == nullptr) return finish(Result::failed, NetworkLine(pcrel::Failure::none, "", es), "no edition in the bundled table");
    report.stage("check", T(es, "Checking for updates...", "Buscando actualizaciones..."));
    report.progress(0);
    report.log("update: " + ed->id + ", program " + rq.app_version + ", the " + region + " game, variant \"" + rq.variant + "\"" +
               (rq.xx.empty() ? "" : ", MH XX " + rq.xx) + (rq.mh4g.empty() ? "" : ", MH4G " + rq.mh4g) + (rq.force_mod ? ", made again" : ""));
    MakeDirs(p.dir);
    Recovery recovered = Recovery::nothing;
    if (!swap_recover(p.swap(), &recovered)) report.log("update: a swap cut short could not be put right");
    else if (recovered != Recovery::nothing)
        report.log(recovered == Recovery::old_restored ? "update: a swap cut short: the old mod put back" : "update: a swap cut short: the old mod deleted");
    if (Exists(p.staging)) {  // (an apply the program's end cut short)
        swap_discard(p.swap());
        report.log("update: a staging folder left by a cut apply thrown away");
    }
    Installed inst;
    std::string why;
    std::string text;
    bool has = false;
    if (ReadText(p.installed_file(), &text)) {
        has = installed_parse(text, &inst, &why);
        if (!has) report.log("update: " + why + ": nothing counts as installed");
        else if (inst.edition != ed->id) has = false, report.log("update: installed.json is of edition " + inst.edition);
    }
    bool force = rq.force_mod;
    // a change of region: the game folder's game is the other region's (the player changed the game in it). The mod is made
    // again from that region's sets, the code library built again, and once the new mod is in place the save follows it
    const bool region_change = has && inst.region != region;
    if (region_change) force = true, report.log("update: the mod was made for the " + inst.region + " game and the game folder has the " + region + " one: made again");
    if (has) {
        std::string code;
        if (!mod_code_digest(p.mod, &code)) force = true, report.log("update: the mod's folder has no code (gone or cut): made again");
        else if (code != inst.mod_code_sha256) force = true, report.log("update: the mod's code is not the one recorded: made again");
    }
    const pcrel::Answer latest = pcrel::latest(ed->repository, ed->release_file, ed->wanted_names(), {}, cancel);
    if (Cancelled(cancel)) return finish(Result::cancelled, NetworkLine(pcrel::Failure::cancelled, "", es), "cancelled");
    PlanInput in;
    in.installed = has ? &inst : nullptr;
    in.force_mod = force;
    in.variant = rq.variant;
    // MH XX as the player gave it: a file moved or deleted since is not a reason to fail at every start (below)
    const bool xx_given = !rq.xx.empty(), want_xx = xx_given && IsFile(rq.xx);
    // (a file kept from a program that offered MH4G is left alone, unless --mount asked for it)
    const bool mh4g_given = !rq.mh4g.empty() && (rq.mh4g_required || ed->offers_mh4g()), want_mh4g = mh4g_given && IsFile(rq.mh4g);
    if (latest.ok) {
        const pcrel::Release& rel = latest.release;
        in.has_release = true;
        in.latest_mod = rel.tag;
        const std::string xx_set = ed->set_name(region, true);
        in.xx = want_xx && !xx_set.empty() && rel.has(xx_set);
        if ((rq.xx_required || (has && want_xx)) && !in.xx)
            return finish(Result::failed, T(es, "This release of Heavenfall has no version with MH XX", "Esta versión de Heavenfall no trae una versión con MH XX"),
                          "the release has no sets with MH XX");
        const std::string set = ed->set_name(region, in.xx);
        in.set_asset = set.empty() ? nullptr : rel.asset(set);
        // MH4G's exclusives: the difference over that set that holds the variant too, never one on top of the variant's
        const std::string mh4g_set = want_mh4g ? ed->set_name(region, in.xx, rq.variant, true) : "";
        in.mh4g = !mh4g_set.empty() && rel.has(mh4g_set);
        if ((rq.mh4g_required || (has && want_mh4g)) && !in.mh4g)
            return finish(Result::failed, T(es, "This release of Heavenfall has no version with Monster Hunter 4G's exclusives",
                                            "Esta versión de Heavenfall no trae los exclusivos de Monster Hunter 4G"),
                          "the release has no sets with MH4G");
        const std::string variant_set = in.mh4g ? mh4g_set : rq.variant.empty() ? "" : ed->set_name(region, in.xx, rq.variant);
        in.variant_asset = variant_set.empty() ? nullptr : rel.asset(variant_set);
        in.set_names_shared = !ed->shared_file.empty();
        in.shared_asset = ed->shared_file.empty() ? nullptr : rel.asset(ed->shared_file);
        report.log("update: the latest release is " + rel.tag + (latest.via_release_file ? " (its release file)" : "") +
                   (want_xx && !in.xx ? ", without sets with MH XX" : "") + (want_mh4g && !in.mh4g ? ", without sets with MH4G" : ""));
    } else {
        in.xx = has ? inst.xx : want_xx, in.mh4g = has ? inst.mh4g : want_mh4g;
        out.offline = true;
        report.log(std::string("update: no release: ") + pcrel::failure_name(latest.failure) + "/" + pcrel::refusal_name(latest.refusal) +
                   " " + latest.detail);
    }
    Plan plan = plan_make(in);
    const bool xx_gone = xx_given && !want_xx, mh4g_gone = mh4g_given && !want_mh4g;
    if (xx_gone || mh4g_gone) {
        // MH XX or MH4G was given and is not there: the mod is made without it, with a note. A mod already made with it that
        // needs no change is left as it is (an unplugged disk is no reason to take that game's content out of it)
        PlanInput keep = in;
        if (xx_gone && has && inst.xx) keep.xx = true;
        if (mh4g_gone && has && inst.mh4g) keep.mh4g = true;
        const bool stays = (keep.xx != in.xx || keep.mh4g != in.mh4g) && plan_make(keep).status == Plan::up_to_date;
        if (stays) in = keep, plan = plan_make(in);
        out.note = (xx_gone ? T(es, "MH XX was not found: ", "No se encontró MH XX: ") + rq.xx + ". " : std::string()) +
                   (mh4g_gone ? T(es, "Monster Hunter 4G was not found: ", "No se encontró Monster Hunter 4G: ") + rq.mh4g + ". " : std::string()) +
                   (stays ? T(es, "Heavenfall stays as it is. Choose it again on the Heavenfall page of the settings.",
                              "Heavenfall se queda como está. Elígelo de nuevo en la página Heavenfall de los ajustes.")
                          : T(es, "Heavenfall is made without it. Choose it again on the Heavenfall page of the settings.",
                              "Heavenfall se hace sin él. Elígelo de nuevo en la página Heavenfall de los ajustes."));
        report.log("update: " + out.note);
    }
    if (plan.status == Plan::refused) {
        if (plan.refusal == Refusal::no_release && !latest.ok) {
            const std::string line = latest.failure != pcrel::Failure::none ? NetworkLine(latest.failure, latest.detail, es)
                                                                             : RefusalLine(Refusal::no_release, es);
            return finish(Result::failed, line, std::string("no release (") + pcrel::failure_name(latest.failure) + ")");
        }
        return finish(Result::failed, RefusalLine(plan.refusal, es), std::string("refused: ") + refusal_name(plan.refusal));
    }
    if (plan.status == Plan::up_to_date) {
        keep_mod_on(p.mods);
        report.progress(1000);
        report.stage("done", T(es, "Heavenfall is up to date", "Heavenfall está al día"));
        return finish(Result::up_to_date, "", has ? "installed " + inst.mod_version : "");
    }
    report.log("update: to " + plan.mod_target + (plan.xx ? " with MH XX" : "") + (plan.mh4g ? " with MH4G" : "") +
               (plan.variant.empty() ? "" : ", variant " + plan.variant) + ", " + std::to_string(plan.list.size()) + " steps");
    std::string files[3];  // the set, the variant's, the shared file
    for (size_t i = 0; i < plan.list.size(); i++) {
        const PlanStep& step = plan.list[i];
        if (Cancelled(cancel)) return finish(Result::cancelled, NetworkLine(pcrel::Failure::cancelled, "", es), "cancelled");
        if (step.kind != Step::apply) {
            report.stage(step_name(step.kind), StepLine(step.kind, es));
            int last = -1;
            const pcrel::Download d = pcrel::download(step.asset, p.downloads(), [&](int64_t done, int64_t total) {
                const int now = plan.permille(i, total <= 0 ? 0.0 : static_cast<double>(done) / static_cast<double>(total));
                if (now != last) report.progress(now), last = now;
            }, cancel);
            if (!d.ok()) {
                const Result r = d.failure == pcrel::Failure::cancelled ? Result::cancelled : Result::failed;
                return finish(r, NetworkLine(d.failure, d.detail, es),
                              step.asset.name + ": " + pcrel::failure_name(d.failure) + " " + d.detail);
            }
            files[step.kind == Step::set ? 0 : step.kind == Step::variant ? 1 : 2] = d.path;
            continue;
        }
        // the save kept before the mod changes (UpdateRunner.saveKept)
        report.stage("backup", T(es, "Copying your save", "Copiando tu partida"));
        std::string error;
        const std::string kept = backup_make(p.backups, p.save_root, has ? inst.mod_version : "none", rq.app_version, NowMs(), &error);
        if (!error.empty())
            return finish(Result::failed, T(es, "The save could not be backed up, so the update did not start",
                                            "No se pudo hacer la copia de seguridad de la partida, así que la actualización no empezó"),
                          "the save's copy: " + error);
        report.log(kept.empty() ? "update: no save to copy" : "update: the save kept in " + kept);
        report.stage("apply", StepLine(Step::apply, es));
        Made made;
        Failed failed;
        if (!Apply(rq, plan, i, files[0], files[1], files[2], report, cancel, &made, &failed)) {
            out.needs_newer = failed.newer;
            return finish(failed.cancelled ? Result::cancelled : Result::failed, failed.line, "apply: " + failed.detail);
        }
        const std::string set_name = ed->set_name(region, plan.xx);
        const pcrel::Asset* set_asset = latest.release.asset(set_name);
        Installed next = has ? inst.applied(plan.mod_target, set_name, set_asset->sha256, plan.xx, made.code_sha256,
                                            made.mod_code_sha256, plan.variant)
                             : Installed::fresh(ed->id, plan.mod_target, set_name, set_asset->sha256, plan.xx, made.code_sha256,
                                                made.mod_code_sha256, plan.variant);
        next.region = region, next.mh4g = plan.mh4g;
        if (region_change) {
            // The new library follows the selected game. Respect an interrupted move the player just resolved.
            next = next.without_library();
            saves::Store copies(saves::PathOf(p.save_root),saves::PathOf(p.backups).parent_path(),saves::PathOf(p.home));
            SaveMoveResult moved;
            if (copies.Again())
                return finish(Result::failed, es ? "Vuelve a empezar la actualización para terminar de mover tu partida."
                                                 : "Start the update again to finish moving your save.", "save question answered");
            try {
                copies.Begin("region");
                moved = save_move_for_region(p.save_root, p.region_backups, inst.region, region, NowMs());
                if (moved.what == SaveMove::failed || moved.what == SaveMove::failed_split) throw std::runtime_error(moved.line);
                copies.Done();
            } catch (const std::exception& e) {
                return finish(Result::failed, FailText(Fail::write_failed, 0, es), e.what() + copies.Status(es));
            }
            report.log("update: " + moved.line);
            if (moved.what != SaveMove::nothing) {
                const char* word = moved.what == SaveMove::moved       ? "moved"
                                   : moved.what == SaveMove::both_kept   ? "both_kept"
                                   : moved.what == SaveMove::failed_split ? "failed_split"
                                                                          : "failed";
                if (!WriteAtomic(p.region_notice_file(), std::string(word) + " " + region + "\n"))
                    report.log("update: " + p.region_notice_file() + " not written");
            }
        }
        const std::string invalid = installed_check(&next);
        if (!invalid.empty() || !write_installed(p, next))
            return finish(Result::failed, FailText(Fail::write_failed, 0, es), invalid.empty() ? "installed.json not written" : invalid);
        inst = next, has = true;
        report.log("update: applied " + plan.mod_target + ", " + std::to_string(made.files) + " files, " +
                   std::to_string(made.bytes >> 20) + " MB, code " + made.code_sha256.substr(0, 12) + ", mod code " +
                   made.mod_code_sha256.substr(0, 12));
        for (const std::string& f : files)
            if (!f.empty()) DeleteFileW(Wide(f).c_str());
    }
    keep_mod_on(p.mods);
    report.progress(1000);
    report.stage("done", T(es, "Heavenfall is updated", "Heavenfall está actualizado"));
    return finish(Result::updated, "", "installed " + inst.mod_version);
}

Library library_now(const Places& p, const LibraryOnDisk& lib) {
    Installed inst;
    const bool has = read_installed(p, &inst);
    const bool present = !lib.path.empty() && IsFile(lib.path);
    std::string code;  // (the mod's code as it is on the disk: "" when the folder has none)
    if (!mod_code_digest(p.mod, &code)) code.clear();
    return library_state(has ? &inst : nullptr, present, lib.id, lib.wanted,
                         has && inst.has_library && present && library_matches(inst.library_file, lib.path), &code);
}

bool record_library(const Places& p, const LibraryOnDisk& lib, std::string* error) {
    Installed inst;
    if (!read_installed(p, &inst)) {
        *error = "nothing installed";
        return false;
    }
    if (lib.path.empty() || lib.id.empty()) {
        *error = "no library or no id";
        return false;
    }
    std::string code;
    if (!mod_code_digest(p.mod, &code)) {
        *error = "the mod's code could not be read";
        return false;
    }
    LibraryFile file;
    if (!library_file_of(lib.path, &file)) {
        *error = "the library could not be read: " + lib.path;
        return false;
    }
    Installed next = inst.with_library(lib.id, code, file);
    const std::string invalid = installed_check(&next);
    if (!invalid.empty() || !write_installed(p, next)) {
        *error = invalid.empty() ? "installed.json not written" : invalid;
        return false;
    }
    return true;
}

// ---- --mount ----------------------------------------------------------------------------------------------------

bool mount_args(const std::vector<std::string>& args, MountArgs* out, std::string* error) {
    MountArgs m;
    bool mount = false;
    for (size_t i = 0; i < args.size(); i++) {
        const std::string& a = args[i];
        auto value = [&](std::string* into) {
            if (i + 1 >= args.size()) return false;
            *into = args[++i];
            return true;
        };
        if (a == "--mount") {
            mount = true;
        } else if (a == "--game-folder") {
            if (!value(&m.game_folder) || m.game_folder.empty()) return *error = "--game-folder needs a folder", false;
        } else if (a == "--variant") {
            if (!value(&m.variant)) return *error = "--variant needs a value (\"\", HUD90, HUD80, HUD70, HUD60, HUD50, TwoScreens)", false;
            if (!variant_known(m.variant)) return *error = "--variant " + m.variant + " is not one of \"\", HUD90, HUD80, HUD70, HUD60, HUD50, TwoScreens", false;
            m.has_variant = true;
        } else if (a == "--xx") {
            if (!value(&m.xx) || m.xx.empty()) return *error = "--xx needs MH XX's .3ds", false;
            m.has_xx = true;
        } else if (a == "--mh4g") {
            if (!value(&m.mh4g) || m.mh4g.empty()) return *error = "--mh4g needs Monster Hunter 4G's .3ds", false;
            m.has_mh4g = true;
        } else {
            return *error = "unknown argument " + a, false;
        }
    }
    if (!mount) return *error = "no --mount", false;
    if (m.game_folder.empty()) return *error = "--mount needs --game-folder <folder>", false;
    *out = m;
    return true;
}

void LineReport::stage(const char* word, const std::string& line) {
    if (std::strcmp(word, "failed") != 0 && std::strcmp(word, "cancelled") != 0) std::fprintf(out_, "@@stage %s\n", word);
    std::fflush(out_);
    log(std::string("[") + word + "] " + line);
}
void LineReport::progress(int permille) {
    const int percent = std::max(0, std::min(100, permille / 10));
    if (percent == last_percent_) return;
    last_percent_ = percent;
    std::fprintf(out_, "@@progress %d\n", percent);
    std::fflush(out_);
}
void LineReport::log(const std::string& line) {
    std::fprintf(stderr, "[heavenfall] %s\n", line.c_str());
    if (log_ != nullptr) std::fprintf(log_, "%s\n", line.c_str()), std::fflush(log_);
}
void LineReport::error(const std::string& line) {
    std::string one = line;
    for (char& c : one)
        if (c == '\n' || c == '\r') c = ' ';
    std::fprintf(out_, "@@error %s\n", one.c_str());
    std::fflush(out_);
    log("error: " + one);
}

int mount(const MountArgs& args, const Places& p, const std::string& base, const std::string& update, const std::string& region,
          bool es, const std::string& app_version, LineReport& report, int lock_wait_ms) {
    // one program at a time: not while the window (or another mode) is running, whose game this would change under it
    RunLock lock;
    if (!lock.take(p.dir, lock_wait_ms)) {
        report.error(running_text(es));
        return kExitRunning;
    }
    // everything is checked before anything is changed: a mount that cannot be made leaves the options and MH XX's path
    if (args.has_xx && !IsFile(args.xx)) {
        report.error(T(es, "MH XX was not found: ", "No se encontró MH XX: ") + args.xx);
        return 1;
    }
    const bool offers_mh4g = !editions().list.empty() && editions().list[0].offers_mh4g();
    if (args.has_mh4g && !offers_mh4g) {
        report.error(T(es, "This version of Heavenfall does not use Monster Hunter 4G", "Esta versión de Heavenfall no usa Monster Hunter 4G"));
        return 1;
    }
    if (args.has_mh4g && !IsFile(args.mh4g)) {
        report.error(T(es, "Monster Hunter 4G was not found: ", "No se encontró Monster Hunter 4G: ") + args.mh4g);
        return 1;
    }
    if (base.empty()) {
        report.error(T(es, "The game was not found in the game folder", "No se encontró el juego en la carpeta del juego"));
        return 1;
    }
    if (update.empty()) {
        report.error(FailText(Fail::update_missing, 0, es));
        return 1;
    }
    use_places(p);
    hfopt::Options options = hfopt::read(p.options_file());
    const std::string variant = args.has_variant ? args.variant : hfopt::variant(options);
    Request rq;
    rq.places = p;
    rq.base = base, rq.update = update, rq.region = region, rq.xx = args.has_xx ? args.xx : "";
    rq.xx_required = args.has_xx;
    rq.mh4g = args.has_mh4g ? args.mh4g : "", rq.mh4g_required = args.has_mh4g;
    rq.variant = variant;
    rq.force_mod = true;
    rq.es = es;
    rq.app_version = app_version;
    const Outcome o = hfhome::update(rq, report);
    if (o.result != Result::updated && o.result != Result::up_to_date) {
        report.error(o.needs_newer ? needs_newer_program_text(es)
                                   : o.error.empty() ? T(es, "The mod could not be made", "No se pudo crear el mod") : o.error);
        return 1;
    }
    // (the mod is made: the options ask for the variant mounted, so that the next start keeps it, and MH XX's path is kept)
    if (args.has_variant) {
        options = options_for_variant(options, variant);
        if (!hfopt::write(p.options_file(), options)) report.log("mount: heavenfall_options.json not written");
    }
    if (!set_xx_path(p, args.has_xx ? args.xx : "")) report.log("mount: xx_path.txt not written");
    // (a path kept from a version that used MH4G stays for the next one that does)
    if (offers_mh4g && !set_mh4g_path_in(p.dir, args.has_mh4g ? args.mh4g : "")) report.log("mount: mh4g_path.txt not written");
    write_flags(p.save_root, options);
    return 0;
}

}  // namespace hfhome
