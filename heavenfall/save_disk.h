#pragma once
#include <filesystem>
#include <vector>
#ifdef _WIN32
#include "../app_native/pc/pc_fsutil.h"
#endif

// Keep ordinary paths in snapshot names, seals and operation notes. On Windows the SD layout alone
// adds over 120 characters. MinGW's directory iterator can enumerate the working directory instead
// of the requested directory past MAX_PATH, even with a long-path-aware manifest.
namespace saves::disk {
namespace fs = std::filesystem;
using Path = fs::path;
#ifdef _WIN32
[[noreturn]] inline void Failed(DWORD error) {
    throw std::system_error(error, std::system_category(), "Save copy");
}
inline std::wstring Native(const Path& path) {
    auto n = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (!n) Failed(GetLastError());
    std::wstring p(n, 0);
    auto length = GetFullPathNameW(path.c_str(), n, p.data(), nullptr);
    if (!length || length >= n) Failed(GetLastError());
    p.resize(length);
    if (p.starts_with(L"\\\\?\\")) return p;
    return p.starts_with(L"\\\\") ? L"\\\\?\\UNC\\" + p.substr(2) : L"\\\\?\\" + p;
}
inline fs::file_type Type(const Path& p) {
    auto a = GetFileAttributesW(Native(p).c_str());
    if (a == INVALID_FILE_ATTRIBUTES) {
        DWORD e = GetLastError();
        if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) return fs::file_type::not_found;
        Failed(e);
    }
    if (a & FILE_ATTRIBUTE_REPARSE_POINT) return fs::file_type::symlink;
    return a & FILE_ATTRIBUTE_DIRECTORY ? fs::file_type::directory : fs::file_type::regular;
}
inline bool exists(const Path& p) { return Type(p) != fs::file_type::not_found; }
inline bool is_directory(const Path& p) { return Type(p) == fs::file_type::directory; }
inline bool is_regular_file(const Path& p) { return Type(p) == fs::file_type::regular; }
inline bool is_symlink(const Path& p) { return Type(p) == fs::file_type::symlink; }
inline uint64_t file_size(const Path& p) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(Native(p).c_str(), GetFileExInfoStandard, &a)) Failed(GetLastError());
    return (uint64_t(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
}
inline std::vector<Path> Children(const Path& dir) {
    std::vector<Path> paths;
    WIN32_FIND_DATAW entry;
    HANDLE h = FindFirstFileW(Native(dir/"*").c_str(), &entry);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        if (e != ERROR_FILE_NOT_FOUND) Failed(e);
        return paths;
    }
    struct Close { HANDLE h; ~Close() { FindClose(h); } } close{h};
    do {
        std::wstring_view name(entry.cFileName);
        if (name != L"." && name != L"..") paths.push_back(dir/name);
    } while (FindNextFileW(h, &entry));
    DWORD e = GetLastError();
    if (e != ERROR_NO_MORE_FILES) Failed(e);
    return paths;
}
inline bool create_directories(Path p) {
    std::vector<Path> missing;
    while (!p.empty() && !disk::is_directory(p)) {
        auto parent = p.parent_path();
        if (parent == p) Failed(ERROR_PATH_NOT_FOUND);
        missing.push_back(p);
        p = parent;
    }
    for (auto i = missing.rbegin(); i != missing.rend(); ++i)
        if (!CreateDirectoryW(Native(*i).c_str(), nullptr)) Failed(GetLastError());
    return !missing.empty();
}
inline bool remove(const Path& p) {
    if (DeleteFileW(Native(p).c_str())) return true;
    DWORD e = GetLastError();
    if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) return false;
    Failed(e);
}
inline void RemoveEmpty(const Path& p) {
    if (RemoveDirectoryW(Native(p).c_str())) return;
    DWORD e = GetLastError();
    if (e != ERROR_DIR_NOT_EMPTY && e != ERROR_FILE_NOT_FOUND && e != ERROR_PATH_NOT_FOUND) Failed(e);
}
inline void Discard(const Path& p) noexcept {
    try { pcfs::remove_tree(Native(p)); } catch (...) {}
}
#else
using fs::exists, fs::is_directory, fs::is_regular_file, fs::is_symlink, fs::file_size, fs::create_directories, fs::remove;
inline std::vector<Path> Children(const Path& dir) {
    std::vector<Path> paths;
    for (auto& e : fs::directory_iterator(dir)) paths.push_back(e.path());
    return paths;
}
inline void RemoveEmpty(const Path& p) { if (fs::exists(p) && fs::is_empty(p)) fs::remove(p); }
inline void Discard(const Path& p) noexcept { std::error_code ec; fs::remove_all(p, ec); }
#endif
} // namespace saves::disk
