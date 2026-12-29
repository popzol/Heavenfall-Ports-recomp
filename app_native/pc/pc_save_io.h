#pragma once

#include <atomic>
#include <filesystem>
#include <string>
#include <vector>
#include <windows.h>

namespace save_io {
namespace fs = std::filesystem;

#ifdef MH4UHF_TEST_HOOKS
enum class Fault { None, ShortWrite, Flush, Close };
inline thread_local Fault fault{};
#endif

inline bool Write(HANDLE file, const void* bytes, DWORD count) {
    DWORD written = 0;
    DWORD request = count;
#ifdef MH4UHF_TEST_HOOKS
    if (fault == Fault::ShortWrite && request) --request;
#endif
    return WriteFile(file, bytes, request, &written, nullptr) && written == count;
}

// Never truncate the destination, even when it is a small marker or the save folder setting.
template <class Writer>
bool Replace(const fs::path& dst, Writer write) {
    std::error_code ec;
    fs::create_directories(dst.parent_path(), ec);
    if (ec) return false;
    static std::atomic<unsigned> serial{};
    fs::path tmp = dst;
    tmp += L".partial-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(serial++);
    HANDLE out = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) return false;
    bool flushed = write(out) && FlushFileBuffers(out);
    bool closed = CloseHandle(out);
#ifdef MH4UHF_TEST_HOOKS
    if (fault == Fault::Flush) flushed = false;
    if (fault == Fault::Close) closed = false;
#endif
    if (flushed && closed && MoveFileExW(tmp.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(tmp.c_str());
    return false;
}

inline bool Text(const fs::path& dst, const std::string& data) {
    return Replace(dst, [&](HANDLE out) { return data.size() <= MAXDWORD && Write(out, data.data(), DWORD(data.size())); });
}

inline bool Copy(const fs::path& src, const fs::path& dst) {
    return Replace(dst, [&](HANDLE out) {
        HANDLE in = CreateFileW(src.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (in == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER size{};
        bool ok = GetFileSizeEx(in, &size);
        char buffer[65536];
        while (ok && size.QuadPart > 0) {
            DWORD n = 0;
            ok = ReadFile(in, buffer, sizeof buffer, &n, nullptr) && n && Write(out, buffer, n);
            size.QuadPart -= n;
        }
        FILETIME time;
        if (ok && GetFileTime(in, nullptr, nullptr, &time)) SetFileTime(out, nullptr, nullptr, &time);
        return CloseHandle(in) && ok && size.QuadPart == 0;
    });
}

inline bool Move(const fs::path& from, const fs::path& to) {
    return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
}

struct Part {
    fs::path staged, live, old;
    bool saved = false, installed = false;
};

// A save can span several directories. Keep every displaced part until the last move
// (including the folder setting or Undo marker) succeeds. Never overwrite a stranded old copy.
template <class Finish>
bool Install(std::vector<Part>& parts, Finish finish) {
    bool ok = true;
    for (auto& part : parts) {
        std::error_code ec;
        fs::create_directories(part.live.parent_path(), ec);
        if (!ec) fs::create_directories(part.old.parent_path(), ec);
        if (ec || fs::exists(part.old, ec) || ec) { ok = false; break; }
        if (fs::exists(part.live, ec)) {
            if (!Move(part.live, part.old)) { ok = false; break; }
            part.saved = true;
        }
        if (ec || !Move(part.staged, part.live)) { ok = false; break; }
        part.installed = true;
    }
    if (ok && finish()) return true;
    for (auto i = parts.rbegin(); i != parts.rend(); ++i) {
        if (i->installed && !Move(i->live, i->staged)) continue;
        if (i->saved) Move(i->old, i->live);
    }
    return false;
}
}  // namespace save_io
