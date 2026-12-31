#pragma once
#include "save_check.h"
#include "save_disk.h"
#include "save_extras.h"
#include <chrono>
#include <set>
#include <sstream>
#include <iomanip>
#include <regex>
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
#ifdef _WIN32
inline HANDLE Reader(const Path& p) {
    return CreateFileW(disk::Native(p).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                       nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
}
#endif
inline Text Read(const Path& p) {
    auto n = disk::file_size(p);
    Require(n <= 64*1024*1024);
    Text value(n, 0);
#ifdef _WIN32
    HANDLE h = Reader(p);
    Require(h != INVALID_HANDLE_VALUE);
    DWORD got;
    bool ok = ReadFile(h,value.data(),DWORD(n),&got,nullptr) && got==n && GetFileSize(h,nullptr)==n;
    Require(CloseHandle(h) && ok);
#else
    std::ifstream in(p, std::ios::binary);
    Require(bool(in.read(value.data(),value.size())) && in.peek() == EOF);
#endif
    return value;
}
inline void Sync(const Path& p) {
#ifdef _WIN32
    if (disk::is_directory(p)) return;
    HANDLE h = CreateFileW(disk::Native(p).c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    Require(h != INVALID_HANDLE_VALUE);
    bool ok = FlushFileBuffers(h); Require(CloseHandle(h) && ok);
#else
    int fd = open(p.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    Require(fd >= 0);
    int rc = fsync(fd); Require(close(fd) == 0 && rc == 0);
#endif
}
inline void Move(const Path& a, const Path& b) {
    disk::create_directories(b.parent_path());
#ifdef _WIN32
    Require(MoveFileExW(disk::Native(a).c_str(), disk::Native(b).c_str(), MOVEFILE_WRITE_THROUGH));
#else
    fs::rename(a,b); Sync(b.parent_path()); Sync(a.parent_path());
#endif
}
inline void Write(const Path& p, const Text& bytes) {
#ifdef _WIN32
    std::ofstream out(disk::Native(p).c_str(), std::ios::binary);
#else
    std::ofstream out(p, std::ios::binary);
#endif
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
inline uint64_t Hash(const Text& bytes, uint64_t h = 14695981039346656037ull) {
    for (unsigned char c : bytes) h = (h ^ c) * 1099511628211ull;
    return h;
}
// Only these files belong to the game. A folder alongside a save is never ours to replace.
using Files = std::set<Path>;
inline void SafeDir(Path dir, const Path& root = {}) {
    for (; dir != dir.root_path(); dir = dir.parent_path()) {
        Require(!disk::is_symlink(dir));
        if (dir == root) break;
    }
}
inline Files Inventory(const Path& root, bool moving = false) {
    static const std::regex data("00000001\\.metadata|00000001/(system|user[123])");
    static const std::regex extra("((user|boss|extdata)/)?(icon|metadata|card(box|[123])|quest[0-9]{1,2}|otomo1|"
        "hf(cheat|option|modset|modreq|heav[0-3]|(old|keep|user|card|xfer)[123]|(x[uc]|set|gqp|dex)[123][ab]))");
    Files files;
    auto parts = Parts();
    for (int i : {0,1,2,3}) {
        auto dir = root/parts[i];
        SafeDir(dir,root);
        if (!disk::exists(dir)) continue;
        // A part has at most one level of game-owned subfolders.
        auto visit = [&](const Path& entry, auto& self) -> void {
            auto utf8 = entry.lexically_relative(dir).generic_u8string();
            Text rel(utf8.begin(),utf8.end());
            bool owned = i<2 ? rel=="user" || rel=="boss" || rel=="extdata" : rel=="00000001";
            if (owned && disk::is_directory(entry)) {
                SafeDir(entry,entry);
                for (auto& child : disk::Children(entry)) self(child,self);
            } else if (std::regex_match(rel,i<2 ? extra : data) || (i<2 && extras::Numbered(Utf(entry.filename())))) {
                Require(!disk::is_symlink(entry) && disk::is_regular_file(entry));
                files.insert(entry.lexically_relative(root));
            } else {
                Require(!owned && (!moving || (i<2 ? rel=="hf_seed" : !rel.starts_with("00000001/"))));
            }
        };
        for (auto& entry : disk::Children(dir)) visit(entry,visit);
    }
    return files;
}
// The length of a stock record, including the original saved before conversion.
inline size_t Bytes(const Text& name) {
    if (name=="system") return 512;
    if (name=="cardbox") return 270336;
    if (name.starts_with("card") || name.starts_with("hfcard")) return 494592;
    return name.starts_with("user") || name.starts_with("hfold") || name.starts_with("hfuser") ? 81408 : 0;
}
inline uint64_t CheckFile(const Text& name, const Text& bytes) {
    if (auto size = Bytes(name)) return Check(bytes,size);
    if (name.starts_with("hf") && !extras::Valid(name,bytes)) throw std::invalid_argument("Damaged Heavenfall data");
    return 0;
}
// Files are copied even when damaged. A restore replaces the playable save, so a partially good
// snapshot must never displace the last fully checked one (marked "." in the in-memory set).
inline Text Tree(const Path& root, const Path& to = {}, Files* good = nullptr, Files* bad = nullptr,
                 const Files& preserved = {}) {
    uint64_t tag = 0;
    bool sound = true;
    for (auto& n : Inventory(root)) {
        if (preserved.contains(n)) continue;
        auto bytes = Read(root/n);
        auto name = Utf(n.filename());
        bool hunter = name.starts_with("user");
        if (good && !(hunter && bytes.empty())) try {
            auto identity = CheckFile(name,bytes);
            if (hunter) {
                Require(disk::exists(root/n.parent_path()/"system"));
                good->insert(n/std::to_string(identity));
            }
            // The same number can hold a different hunter or an unfinished replacement.
            if (extras::Numbered(name)) good->insert(n/std::to_string(Hash(bytes)));
            good->insert(n);
        } catch (...) { sound = false; if (bad) bad->insert(n); }
        tag = Hash(bytes,Hash(std::to_string(bytes.size()),Hash(Utf(n),tag)));
        if (!to.empty()) { disk::create_directories((to/n).parent_path()); Write(to/n,bytes); }
    }
    if (good && sound) good->insert(".");
#ifndef _WIN32
    if (!to.empty()) {
        for (auto& e : fs::recursive_directory_iterator(to)) if (e.is_directory()) Sync(e.path());
        Sync(to);
    }
#endif
    return std::to_string(tag);
}

struct Store {
    Path root, backups, home;
    Store(Path r, Path b, Path h) : root(r.lexically_normal()), backups(std::move(b)), home(std::move(h)) {}
    inline static Path answeredRegion;
    // True once after a region note was answered: that update stops, and the next one moves the save.
    bool Again() const {
        if (answeredRegion!=root) return false;
        answeredRegion.clear();
        return true;
    }
    Path Note() const { return backups/"auto/operation"; }
    Path Group() const { return Note().parent_path()/std::to_string(Hash(Utf(root))); }
    Text Seal(const Path& p, const Text& tag) const { return "HF1.4 "+Utf(root)+"\n"+Utf(p.filename())+"\n"+tag; }
    bool Valid(const Path& p, Files* good = nullptr) const try {
        return !disk::is_symlink(p) && Read(p/".complete") == Seal(p,Tree(p,{},good));
    } catch (...) { return false; }
    bool Sound() const try {
        Files good, bad;
        Tree(root,{},&good,&bad);
        return bad.empty();
    } catch (...) { return false; }
    std::set<Path,std::greater<>> List() const {
        std::set<Path,std::greater<>> found;
        if (disk::exists(Group())) for (auto& d : disk::Children(Group()))
            if (!disk::is_symlink(d) && disk::is_directory(d) && disk::is_regular_file(d/".complete")) found.insert(d);
        return found;
    }
    // The newest copy, or the newest one where `required` is still good.
    Path Latest(const Path& required = {}) const {
        Path fallback;
        for (auto& d : List()) {
            Files good;
            if (!Valid(d,required.empty() ? nullptr : &good)) continue;
            if (required.empty()) return d;
            if (!good.contains(required)) continue;
            if (good.contains(".")) return d;
            if (fallback.empty()) fallback = d;
        }
        return fallback;
    }
    // "Play as it is" holds for that file as it is now, until a newer good copy of it exists.
    Path Accepted() const { return Note().parent_path()/"accepted"; }
    Text Mark(const Path& n) const {
        auto bytes = Read(root/n);
        return Utf(root/n)+"\t"+std::to_string(bytes.size())+"\t"+std::to_string(Hash(bytes))+"\t"+Utf(Latest(n).filename())+"\n";
    }
    // A missing slot is normal. An empty file is ambiguous until a checked copy shows it was occupied.
    Path Damaged() const {
        auto inventory = Inventory(root);
        for (int group : {0,1,2}) for (auto& n : inventory) {
            auto name = Utf(n.filename());
            if (group != (name.starts_with("hf") ? 2 : name.starts_with("card") ? 1 : 0)) continue;
            if (!Bytes(name) && !name.starts_with("hf")) continue;
            try { CheckFile(name,Read(root/n)); }
            catch (const std::invalid_argument&) {
                if (!Latest(n).empty() && (!disk::exists(Accepted()) || Read(Accepted()).find(Mark(n))==Text::npos)) return n;
            }
        }
        return {};
    }
    Path Take(const auto& unchanged) const {
        auto tag = Tree(root);
        {
            auto last = Latest();
            if (!last.empty() && Read(last/".complete")==Seal(last,tag)) { Require(unchanged()); return last; }
        }
        auto stamp = Stamp(); auto tmp = Group()/("."+stamp), dest = Group()/stamp;
        SafeDir(Group(),backups);
        Require(unchanged() && disk::create_directories(tmp));
        try {
            Write(tmp/".partial", Seal(tmp,"pending"));
            Require(Tree(root,tmp)==tag && Tree(tmp)==tag && unchanged());
            Write(tmp/".complete",Seal(dest,tag));
            Sync(tmp); Sync(Note().parent_path()); Require(unchanged()); Move(tmp,dest);
            disk::remove(dest/".partial");
        } catch (...) { disk::Discard(tmp); throw; }
        Prune();
        return dest;
    }
    bool Seed() const try {
        if (!disk::exists(Note()) && !Inventory(root).empty()) Take([]{return true;});
        return true;
    } catch (...) { std::fprintf(stderr,"[save] Startup snapshot unavailable.\n"); return false; }
    void Retire(const Path& d) const {
        auto own = Inventory(d);
        own.insert(".complete");
        if (disk::is_regular_file(d/".partial") && Read(d/".partial")==Seal(d,"pending")) own.insert(".partial");
        for (auto& n : own) disk::remove(d/n);
        for (auto& n : own) for (auto dir = n.parent_path(); !dir.empty(); dir=dir.parent_path())
            disk::RemoveEmpty(d/dir);
        disk::RemoveEmpty(d);
    }
    void Prune() const try {
        if (disk::exists(Note())) return;
        for (auto& d : disk::Children(Group())) {
            if (Utf(d.filename()).starts_with(".") && !disk::is_symlink(d) && disk::is_regular_file(d/".partial")
                && Read(d/".partial")==Seal(d,"pending")) Retire(d);
        }
        std::vector<Files> kept;
        for (auto& d : List()) {
            Files files;
            if (!Valid(d,&files)) continue;
            if (kept.size()<3 || std::none_of(kept.begin(),kept.end(),[&](auto& newer){
                return std::includes(newer.begin(),newer.end(),files.begin(),files.end());
            })) { kept.push_back(std::move(files)); continue; }
            Retire(d);
        }
    } catch (...) { std::fprintf(stderr,"[save] Could not trim automatic backups.\n"); }
    struct Operation { Text kind, path, id, stamp, folder; };
    Operation Pending() const {
        Operation op;
        if (!disk::exists(Note())) return op;
        SafeDir(Note().parent_path(),backups);
        Require(!disk::is_symlink(Note()));
        std::istringstream in(Read(Note()));
        std::getline(in,op.kind); std::getline(in,op.path); std::getline(in,op.id); std::getline(in,op.stamp);
        std::getline(in,op.folder,'\0');
        auto stamp = [](const Text& s){ return s.size()>20 && s.find_first_not_of("0123456789_-")==Text::npos; };
        Require(stamp(op.id) && stamp(op.stamp) && PathOf(op.path).is_absolute() &&
            std::regex_match(op.kind,std::regex("import|undo|folder|region|migration|quests|restore")));
        return op;
    }
    void Record(Text kind, const Path& copy) const {
        Text note = kind+"\n"+Utf(root)+"\n"+Utf(copy.filename())+"\n"+Stamp()+"\n";
        if (kind=="folder" && disk::exists(home/"save_folder.txt")) note += Read(home/"save_folder.txt");
        Path tmp = copy/("."+Stamp());
        Write(tmp,note); Move(tmp,Note());
    }
    // The live save as it is, in a folder of its own inside the save folder, unless one already holds all of it.
    void KeepAside(const Text& name) const {
        auto live = Inventory(root);
        auto now = Tree(root);
        for (auto& e : disk::Children(root)) {
            if (!Utf(e.filename()).starts_with("save-damaged-") || disk::is_symlink(e) || !disk::is_directory(e)) continue;
            if (std::all_of(live.begin(),live.end(),[&](auto& n){
                return disk::exists(e/n) && Read(e/n)==Read(root/n); })) return;
        }
        auto stage = root/(".save-"+Stamp());
        Require(disk::create_directories(stage));
        Require(Tree(root,stage)==now && Tree(stage)==now);
        Move(stage,root/("save-damaged-"+name));
    }
    void Begin(Text kind, const Path& instruction = {}) const {
        Require(!disk::exists(Note()));
        if (!instruction.empty()) { Require(disk::remove(instruction)); Sync(instruction.parent_path()); }
        if (kind=="region") Inventory(root,true);
        disk::create_directories(root);
        if (!Sound()) KeepAside(Stamp());  // (copies get pruned; what the player replaces stays)
        Record(kind,Take([]{return true;}));
    }
    void Clear() const {
        if (!Pending().id.empty()) { Require(disk::remove(Note())); Sync(Note().parent_path()); }
    }
    // Only for the folder the note names: a save somewhere else says nothing about it.
    void Done() const {
        if (Pending().path==Utf(root)) Clear();
    }
    void Restore(const Path& copy, const Text& asideId = {}) const {
        bool importing = asideId.empty();
        Require(importing || Valid(copy));
        SafeDir(root,root);
        auto stage = root/(".save-"+Stamp());
        Require(disk::create_directories(stage));
        struct Cleanup {
            Path p;
            ~Cleanup() { disk::Discard(p); }
        } cleanup{stage};
        auto tag = Tree(copy,stage);
        Require(tag==Tree(stage) && (importing || Read(copy/".complete")==Seal(copy,tag)));
        if (!importing) KeepAside(asideId+"-"+Stamp());
        auto next = Inventory(stage), live = Inventory(root);
        auto parts = Parts();
        auto part = [&](const Path& n) {
            int i = 0;
            while (i<3 && !n.generic_string().starts_with(parts[i].generic_string()+"/")) ++i;
            return i;
        };
        // A system file replaces all slots of that title. A foreign bank would be ignored, but an
        // older import of the same hunter can match it. Keep the old set together outside play.
        auto recovery = [](const Path& n) { return extras::Numbered(Utf(n.filename())); };
        bool ext[2]{};
        for (auto& n : next) if (int i = part(n); i<2 && !recovery(n)) ext[i] = true;
        auto stale = [&](const Path& n) {
            int i = part(n);
            if (i>=2 || ext[i] || !next.contains(parts[i+2]/"00000001/system")) return false;
            auto name = Utf(n.filename());
            return name.starts_with("hf") && !extras::Numbered(name) && name.find_first_of("123")!=Text::npos;
        };
        if (importing && std::any_of(live.begin(),live.end(),stale)) KeepAside(Stamp());
        auto replacing = [&](const Path& n) {
            if (recovery(n)) return next.contains(n);
            if (!importing) return true;
            int i = part(n);
            if (i<2) return ext[i] || stale(n);
            return next.contains(parts[i]/"00000001/system") && (n.filename()!="00000001.metadata" || next.contains(n));
        };
        for (auto& n : next) SafeDir((root/n).parent_path(),root);
        // Older copies can predate the numbered archives. They never select a live bank.
        Files preserved;
        for (auto& n : live) {
            if (replacing(n)) Require(disk::remove(root/n));
            else if (!importing) preserved.insert(n);
        }
        for (auto& n : next) if (replacing(n)) {
            Move(stage/n,root/n);
            Require(Read(root/n)==Read(copy/n));
        }
        if (!importing) Require(Tree(root,{},nullptr,nullptr,preserved)==tag);
    }
    // A prompt is read-only. Echo its snapshot id on the explicit choice to avoid acting on a different copy.
    struct Prompt { Text id, message, restore, keep; };
    Prompt Offer(bool es) const {
        auto op = Pending();
        Text id = op.id, what;
        bool pending = !id.empty() && op.kind!="restore";
        if (pending) {
            what = es ? "La operación de guardado no terminó." : "The save operation did not finish.";
        } else if (!id.empty()) {
            what = es ? "La restauración de la copia no terminó." : "Restoring the copy did not finish.";
        } else {
            auto bad = Damaged();
            if (bad.empty()) return {};
            id = Utf(Latest(bad).filename());
            auto file = Utf(bad.filename());
            auto where = Utf(bad.generic_u8string().c_str());
            Text region = where.find("00126100")!=Text::npos || where.find("00001261/")!=Text::npos ? " (EUR)" : " (USA)";
            if (file.starts_with("user"))
                what = (es ? "El archivo del cazador " : "Hunter slot ") + file.substr(4) + region + (es ? " está dañado." : " is damaged.");
            else if (file.starts_with("hf"))
                what = (es ? "El archivo de Heavenfall " : "Heavenfall file ") + file + region + (es ? " está dañado." : " is damaged.");
            else
                what = (file=="system" ? (es ? "Los datos del sistema" : "System data") :
                    (es ? "Los datos de las tarjetas de gremio" : "Guild Card data")) + region +
                    (es ? " están dañados." : " is damaged.");
        }
        auto time = id.substr(11,8);
        std::replace(time.begin(),time.end(),'-',':');
        return {id, what + (es ? " Copia del " : " Backup from ") + id.substr(0,10)+" "+time+" UTC." +
                  (es ? " Restaurar sustituye toda la partida." : " Restoring replaces the whole save."),
            pending ? (es ? "Volver a la partida anterior" : "Go back to the save from before") :
                      (es ? "Restaurar esa copia" : "Restore that copy"),
            pending ? (es ? "Conservar lo que hay" : "Keep what is there") : (es ? "Jugar tal cual" : "Play as it is")};
    }
    Text Status(bool es) const try {
        Text names;
        Files checked;
        auto tag = Tree(root,{},&checked);
        for (auto& n : checked) if (Utf(n.filename()).starts_with("user"))
            names += Text(names.empty() ? " " : ", ")+Utf(n.filename()).substr(4)+
                (Utf(n).find("00126100")!=Text::npos ? " (EUR)" : " (USA)");
        auto result = names.empty() ? Text(es ? "No hay cazadores verificados." : "No verified hunters.") :
            (es ? "Cazadores verificados:" : "Verified hunters:")+names+".";
        try {
            auto op = Pending();
            if (op.path==Utf(root) && Valid(Group()/op.id))
                result += Read(Group()/op.id/".complete")==Seal(op.id,tag) ?
                    (es ? " Coincide con la copia anterior." : " This matches the earlier copy.") :
                    (es ? " Es distinta de la copia anterior." : " This differs from the earlier copy.");
        } catch (...) {}
        return result;
    } catch (...) { return es ? "No se pudo verificar la partida actual." : "The current save could not be verified."; }
    void Answer(const Text& selected, bool restore) const {
        Require(!selected.empty() && Offer(false).id==selected);
        auto asked = Pending();
        if (asked.kind=="region") answeredRegion = root;
        if (!restore) {
            if (asked.id.empty() || asked.kind=="restore") if (auto bad = Damaged(); !bad.empty())
                Write(Accepted(),(disk::exists(Accepted()) ? Read(Accepted()) : Text())+Mark(bad));
            Clear();
            return;
        }
        if (!disk::exists(Note())) Record("restore",Group()/selected);
        auto op = Pending();
        Store dest{PathOf(op.path),backups,home};
        Require(op.id==selected && disk::is_directory(dest.root));
        dest.Restore(dest.Group()/selected,op.stamp);
        if (op.kind=="folder") {
            if (op.folder.empty()) disk::remove(home/"save_folder.txt"); else Write(home/"save_folder.txt",op.folder);
        }
        Clear();
    }
};
} // namespace saves
