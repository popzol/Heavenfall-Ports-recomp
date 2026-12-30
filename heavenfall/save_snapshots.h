#pragma once
#include "save_check.h"
#include <chrono>
#include <set>
#include <sstream>
#include <iomanip>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace saves {
namespace fs = std::filesystem;
using Path = fs::path;
using Text = std::string;
inline Text Utf(const Path& p) { auto s = p.u8string(); return {s.begin(), s.end()}; }
inline Path PathOf(const Text& s) { return Path(std::u8string(s.begin(), s.end())); }
inline void Require(bool ok) { if (!ok) throw std::runtime_error("Cannot verify save copy"); }
inline Text Read(const Path& p) {
    std::ifstream in(p, std::ios::binary);
    auto n = fs::file_size(p);
    Require(n <= 64*1024*1024);
    Text value(n, 0);
    Require(bool(in.read(value.data(),value.size())) && in.peek() == EOF);
    return value;
}
inline void Sync(const Path& p) {
#ifdef _WIN32
    if (fs::is_directory(p)) return;
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    Require(h != INVALID_HANDLE_VALUE);
    bool ok = FlushFileBuffers(h); Require(CloseHandle(h) && ok);
#else
    int fd = open(p.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    Require(fd >= 0);
    int rc = fsync(fd); Require(close(fd) == 0 && rc == 0);
#endif
}
inline void Move(const Path& a, const Path& b) {
    fs::create_directories(b.parent_path());
#ifdef _WIN32
    Require(MoveFileExW(a.c_str(), b.c_str(), MOVEFILE_WRITE_THROUGH));
#else
    fs::rename(a,b); Sync(b.parent_path()); Sync(a.parent_path());
#endif
}
inline void Write(const Path& p, const Text& bytes) {
    std::ofstream out(p, std::ios::binary);
    out.write(bytes.data(), bytes.size()); out.close();
    Require(bool(out)); Sync(p);
}
inline Text Stamp() {
    auto now = std::chrono::system_clock::now();
    auto t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    std::ostringstream s;
    s << std::put_time(&tm, "%Y-%m-%d_%H-%M-%S") << "-" << now.time_since_epoch().count();
    return s.str();
}
inline auto Parts() {
    Path sd = "sdmc/Nintendo 3DS/00000000000000000000000000000000/00000000000000000000000000000000";
    return std::array{sd/"extdata/00000000/00001261", sd/"extdata/00000000/00001263",
                      sd/"title/00040000/00126100/data", sd/"title/00040000/00126300/data"};
}
using Hunters = std::set<uint64_t>;
inline Hunters Inspect(const Path& root, const Path& last = {}) {
    Hunters who;
    for (int i : {2,3}) {
        auto slot = Parts()[i]/"00000001";
        auto system = root/slot/"system";
        bool present = fs::exists(system);
        if (present) {
            if (fs::file_size(system) != 512) throw std::invalid_argument("Damaged system");
            Check(system,512);
        } else if (!last.empty() && fs::exists(last/slot/"system")) throw std::invalid_argument("Missing system");
        for (auto file : {"user1","user2","user3"}) {
            auto name = slot/file;
            auto size = fs::exists(root/name) ? fs::file_size(root/name) : 0;
            if (size && present && size >= 81408 && size <= 524288) who.insert(Check(root/name,81408));
            else if (size || (!last.empty() && fs::exists(last/name) && fs::file_size(last/name)))
                throw std::invalid_argument("Missing or short hunter");
        }
    }
    return who;
}
// Inventory includes every name, empty directory, length and content. Never follow links out of the save.
inline uint64_t Hash(const Text& bytes, uint64_t h = 14695981039346656037ull) {
    for (unsigned char c : bytes) h = (h ^ c) * 1099511628211ull;
    return h;
}
inline Text Tree(const Path& root, const Path& to = {}) {
    uint64_t tag = 0;
    for (auto& dir : Parts()) if (fs::exists(root/dir)) {
        Require(!fs::is_symlink(root/dir));
        std::set<Path> names{dir};
        for (auto& e : fs::recursive_directory_iterator(root/dir)) {
            Require(!e.is_symlink()); names.insert(e.path().lexically_relative(root));
        }
        for (auto& n : names) {
            tag = Hash(Utf(n),tag);
            if (fs::is_directory(root/n)) { if (!to.empty()) fs::create_directories(to/n); continue; }
            auto data = Read(root/n);
            tag = Hash(data,Hash(std::to_string(data.size()),tag));
            if (!to.empty()) Write(to/n,data);
        }
    }
    if (!to.empty()) {
        for (auto& e : fs::recursive_directory_iterator(to)) if (e.is_directory()) Sync(e.path());
        Sync(to);
    }
    return std::to_string(tag);
}
struct Store {
    Path root, backups, home;
    Store(Path r, Path b, Path h) : root(r.lexically_normal()), backups(std::move(b)), home(std::move(h)) {}
    Path Area() const { return backups/"auto"; }
    Path Group() const { return Area()/std::to_string(Hash(Utf(root))); }
    Path Note() const { return Area()/"operation"; }
    Text Seal(const Path& p) const { return "HF1.4 " + Utf(root) + "\n" + Utf(p.filename()) + "\n" + Tree(p); }
    bool Valid(const Path& p) const try {
        return !fs::is_symlink(p) && Read(p/".complete") == Seal(p);
    } catch (...) { return false; }
    std::set<Path,std::greater<>> List() const {
        std::set<Path,std::greater<>> found;
        if (fs::exists(Group())) for (auto& d : fs::directory_iterator(Group()))
            if (!d.is_symlink() && d.is_directory() && fs::is_regular_file(d.path()/".complete")) found.insert(d.path());
        return found;
    }
    Path Latest() const {
        for (auto& d : List()) if (Read(d/".complete").starts_with("HF1.4 "+Utf(root)+"\n"+Utf(d.filename())+"\n")) return d;
        return {};
    }
    Path Take(const auto& unchanged, bool automatic = false) const {
        auto stamp = Stamp(); auto tmp = Group()/("."+stamp), dest = Group()/stamp;
        Require(fs::create_directories(tmp));
        try {
            auto tag = Tree(root,tmp);
            Inspect(tmp,automatic ? Latest() : Path{});
            Require(Tree(tmp) == tag && unchanged());
            Write(tmp/".complete", "HF1.4 " + Utf(root) + "\n" + stamp + "\n" + tag);
            Sync(tmp); Sync(Area()); Require(unchanged()); Move(tmp,dest);
        } catch (...) { std::error_code ec; fs::remove_all(tmp,ec); throw; }
        return dest;
    }
    void Prune() const try {
        if (fs::exists(Note())) return;
        Hunters seen; unsigned good = 0;
        for (auto& d : List()) if (Valid(d)) {
            auto who = Inspect(d);
            auto count = seen.size(); seen.insert(who.begin(),who.end());
            if (++good > 3 && seen.size() == count) fs::remove_all(d);
        }
    } catch (...) { std::fprintf(stderr,"[save] Could not trim automatic backups.\n"); }
    void Begin(Text kind, const Path& instruction = {}) const {
        Require(!fs::exists(Note()));
        if (!instruction.empty()) { Require(fs::remove(instruction)); Sync(instruction.parent_path()); }
        fs::create_directories(root);
        auto copy = Take([]{return true;},true);
        Text note = kind+"\n"+Utf(root)+"\n"+Utf(copy.filename())+"\n";
        if (kind=="folder" && fs::exists(home/"save_folder.txt")) note += Read(home/"save_folder.txt");
        Write(copy/".note",note); Move(copy/".note",Note());
    }
    void Done() const {
        Take([]{return true;});
        Require(fs::remove(Note())); Sync(Area()); Prune();
    }
    void Restore(const Path& copy, bool importing = false) const {
        Require(importing || Valid(copy));
        auto aside = root/("save-damaged-"+Stamp()), stage = aside/"replacement";
        Require(fs::create_directories(stage));
        auto tag = Tree(copy,stage);
        Require(tag == Tree(stage));
        Inspect(stage);
        auto parts = Parts();
        for (unsigned i = 0; i < 4; ++i) {
            if (importing && !fs::exists(stage/parts[2+i%2]/"00000001/system")) continue;
            const auto& part = parts[i];
            if (fs::exists(root/part)) Move(root/part,aside/part);
            if (fs::exists(stage/part)) Move(stage/part,root/part);
        }
        if (importing) fs::remove_all(aside);
        else Require(Tree(root) == Tree(copy));
    }
    Text Start() const try {
        if (fs::exists(Note())) {
            Text raw = Read(Note()), kind, path, id;
            std::istringstream in(raw);
            std::getline(in,kind); std::getline(in,path); std::getline(in,id);
            Require(!id.empty() && id.find_first_not_of("0123456789_-")==Text::npos);
            Store dest{PathOf(path),backups,home};
            Require(dest.root.is_absolute() && fs::is_directory(dest.root));
            dest.Restore(dest.Group()/id);
            if (kind == "folder") {
                Text old{std::istreambuf_iterator<char>(in),{}};
                if (old.empty()) fs::remove(home/"save_folder.txt"); else Write(home/"save_folder.txt",old);
            }
            if (kind == "migration") Write(home/"home.txt",Utf(home));
            if (dest.Latest() != dest.Group()/id) dest.Take([]{return true;});
            Require(fs::remove(Note())); Sync(Area());
            return "Interrupted "+kind+". Restored save from "+id.substr(0,19)+" UTC.";
        }
        auto latest = Latest();
        if (latest.empty()) return {};
        try { Inspect(root,latest); }
        catch (const std::invalid_argument&) {
            for (auto& d : List()) if (Valid(d)) {
                Restore(d);
                return "Damaged save kept aside. Restored "+Utf(d.filename()).substr(0,19)+" UTC.";
            }
        }
        return {};
    } catch (...) { return "Save copy unavailable. Check storage and backups."; }
};
} // namespace saves
