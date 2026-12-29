#pragma once

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

// Also read by SaveIO.java. All paths are relative to one save volume.
// A prepared manifest means roll back. Renaming it commits every part.
// The old generation is disposable only after that rename is durable.
namespace save_journal {
namespace fs = std::filesystem;
struct Part {
    fs::path staged, live, old;
    bool saved = false;
};

inline bool Sync(const fs::path& dir) {
#ifdef _WIN32
    (void)dir;  // MoveFileExW below uses WRITE_THROUGH.
    return true;
#else
    const int fd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return false;
    const bool ok = ::fsync(fd) == 0;
    return ::close(fd) == 0 && ok;
#endif
}

inline bool Parents(const fs::path& dir) {
    std::error_code ec;
    if (dir.empty() || fs::is_directory(dir, ec)) return true;
    const auto parent = dir.parent_path();
    if (dir == parent || !Parents(parent)) return false;
    return fs::create_directory(dir, ec) && Sync(parent.empty() ? "." : parent);
}

inline bool Move(const fs::path& from, const fs::path& to) {
#ifdef _WIN32
    return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::error_code ec;
    if (fs::exists(to, ec) || ec) return false;
    fs::rename(from, to, ec);
    return !ec && Sync(to.parent_path()) && (from.parent_path() == to.parent_path() || Sync(from.parent_path()));
#endif
}

// Re-read the complete selection after copying every part, including
// membership and optional files. A file changing mid-copy aborts publication.
inline bool Same(const fs::path& src, const fs::path& dst) {
    std::error_code ec;
    if (!fs::exists(src, ec)) return !ec && !fs::exists(dst, ec) && !ec;
    if (fs::is_symlink(src, ec) || ec) return false;
    if (fs::is_directory(src, ec)) {
        for (fs::directory_iterator it(src, ec), end; !ec && it != end; it.increment(ec)) {
            const auto name = it->path().filename();
            if (name.native().starts_with(fs::path(".mh4n-").native())) continue;
            if (!Same(it->path(), dst / name)) return false;
        }
        if (ec) return false;
        for (fs::directory_iterator it(dst, ec), end; !ec && it != end; it.increment(ec))
            if (!fs::exists(src / it->path().filename(), ec)) return false;
        return !ec;
    }
    if (ec) return false;
    std::ifstream a(src, std::ios::binary), b(dst, std::ios::binary);
    if (!a || !b) return false;
    std::array<char, 8192> x, y;
    do {
        a.read(x.data(), x.size());
        b.read(y.data(), y.size());
        if (a.gcount() != b.gcount() || !std::equal(x.begin(), x.begin() + a.gcount(), y.begin())) return false;
    } while (a && b);
    return a.eof() && b.eof() && !a.bad() && !b.bad();
}

inline bool Safe(const fs::path& path) {
    if (path.empty() || path.has_root_path()) return false;
    for (const auto& part : path) {
        if (part.empty() || part == ".." || part == "." || part.native().find_first_of(
                fs::path("\r\n\\:").native()) != fs::path::string_type::npos) return false;
    }
    return true;
}

inline bool Rollback(const fs::path& root, const std::vector<Part>& parts, bool restart) {
    std::error_code ec;
    for (auto i = parts.rbegin(); i != parts.rend(); ++i) {
        const bool old = fs::exists(i->old, ec);
        if (ec) return false;
        const bool live = fs::exists(i->live, ec);
        if (ec) return false;
        if (i->saved && !old) {
            if (!live) return false;
            continue;  // untouched or already restored
        }
        if (live) {
            auto dest = i->staged;
            // 1.3.0 can have saved into the interrupted installation. Never
            // discard that generation with a scratch tree. Region moves use
            // real sources, so put those back where they came from.
            const auto rel = dest.lexically_relative(root);
            const bool scratch = !rel.empty() && (rel.begin()->native().starts_with(fs::path(".mh4").native()) ||
                                                 dest.extension() == ".importing");
            if (dest.empty() || (restart && scratch) || fs::exists(dest, ec)) {
                if (ec) return false;
                for (unsigned n = 0;; ++n) {
                    dest = root / ".mh4n-rescued" / std::to_string(n);
                    if (!fs::exists(dest, ec)) break;
                }
                if (ec || !Parents(dest.parent_path())) return false;
            }
            if (ec || !Move(i->live, dest)) return false;
        }
        if (old && !Move(i->old, i->live)) return false;
    }
    return true;
}

// Do not descend into reparse points (including Windows junctions).
inline bool Clear(const fs::path& path) {
    std::error_code ec;
    if (!fs::exists(path, ec)) return !ec;
#ifdef _WIN32
    if (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) return false;
#else
    if (fs::is_symlink(path, ec) || ec) return false;
#endif
    if (fs::is_directory(path, ec)) {
        for (fs::directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec))
            if (!Clear(it->path())) return false;
    }
    return !ec && fs::remove(path, ec);
}

inline bool Recover(const fs::path& root, bool restart = true) {
    const auto pending = root / ".mh4n-txn", done = root / ".mh4n-done";
    std::error_code ec;
    if (fs::exists(done, ec)) {
        if (fs::exists(pending, ec) || ec) return false;
        // Never follow a list of deletion targets supplied by a shared folder.
        if (!Sync(root) || !Clear(root / ".mh4n-prior") || !fs::remove(done, ec) || !Sync(root)) return false;
    }
    if (ec || !fs::exists(pending, ec)) return !ec;
    std::ifstream input(pending, std::ios::binary);
    std::string flag, src, dst, old;
    if (!std::getline(input, flag) || flag != "HF1") return false;
    std::vector<Part> parts;
    while (std::getline(input, flag) && flag != "end") {
        if ((flag != "1" && flag != "0") || !std::getline(input, src) ||
            !std::getline(input, dst) || !std::getline(input, old)) return false;
        const auto utf8 = [](const std::string& str) { return fs::path(std::u8string(str.begin(), str.end())); };
        const auto a = utf8(src), b = utf8(dst), c = utf8(old);
        if ((!src.empty() && !Safe(a)) || !Safe(b) || !Safe(c)) return false;
        parts.push_back({src.empty() ? fs::path() : root / a, root / b, root / c, flag == "1"});
    }
    if (!input || flag != "end" || parts.empty()) return false;
    input.close();
    return Rollback(root, parts, restart) && fs::remove(pending, ec) && Sync(root);
}

template <class Write, class Finish>
bool Install(const fs::path& root, std::vector<Part>& parts, Write write, Finish finish) {
    if (parts.empty() || !Recover(root)) return false;
    std::error_code ec;
    std::ostringstream plan;
    plan << "HF1\n";
    for (auto& p : parts) {
        if (!Parents(p.live.parent_path()) || !Parents(p.old.parent_path()) ||
            fs::exists(p.old, ec) || ec || (!p.staged.empty() && !fs::exists(p.staged, ec))) return false;
        p.saved = fs::exists(p.live, ec);
        if (ec) return false;
        plan << (p.saved ? "1\n" : "0\n");
        for (const auto& path : {p.staged, p.live, p.old}) {
            if (!path.empty()) {
                auto relative = path.lexically_normal().lexically_relative(root.lexically_normal());
                if (!Safe(relative)) return false;
                const auto bytes = relative.generic_u8string();
                plan.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
            }
            plan << '\n';
        }
    }
    plan << "end\n";
    const auto pending = root / ".mh4n-txn";
    if (!write(pending, plan.str())) return false;
    bool ok = true;
    for (auto& p : parts) {
        if ((p.saved && !Move(p.live, p.old)) || (!p.staged.empty() && !Move(p.staged, p.live))) {
            ok = false;
            break;
        }
    }
    ok = ok && finish() && Move(pending, root / ".mh4n-done");
    const bool recovered = Recover(root, false);
    return ok && recovered;
}
}  // namespace save_journal
