// Heavenfall for PC: a folder deleted without ever following a link out of it. The standard library's remove_all, under
// libc++ on Windows, may descend into a directory junction (or a symbolic link) inside the folder and delete what the
// link points to; the program deletes folders of its own (the update's staging and download folders, the old mod, the
// program's old files) where a player's own junction could be. Here a link is removed itself and never entered.
#pragma once

#include <windows.h>

#include <string>

namespace pcfs {

// The file or folder at `path` (wide, Windows' own separators or not) with everything in it, true when nothing is left.
// A directory link (junction or symbolic link) inside it goes as a link; its target stays as it was.
inline bool remove_tree(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) return true;
    if (attributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(path.c_str(), attributes & ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY));
    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) return DeleteFileW(path.c_str()) != 0;
    if (!(attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        WIN32_FIND_DATAW found;
        HANDLE find = FindFirstFileW((path + L"\\*").c_str(), &found);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                const std::wstring name = found.cFileName;
                if (name == L"." || name == L"..") continue;
                remove_tree(path + L"\\" + name);
            } while (FindNextFileW(find, &found));
            FindClose(find);
        }
    }
    return RemoveDirectoryW(path.c_str()) != 0;  // (a link: the link itself)
}

// The same for a UTF-8 name
inline bool remove_tree_utf8(const std::string& utf8) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring wide(static_cast<size_t>(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), n);
    return remove_tree(wide);
}

}  // namespace pcfs
