#pragma once

#include <atomic>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>
#include <windows.h>
#include "../../mh4n/native/src/services/fs/save_journal.h"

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

using save_journal::Move;
using save_journal::Part;
using save_journal::Recover;
using save_journal::Same;

inline bool Prepare(const fs::path& root, bool selected = false) {
    std::error_code ec;
    for (const char* name : {"mh4u-in-use.txt", ".mh4u-in-use"}) {
        const auto marker = root / name;
        if (!fs::exists(marker, ec)) {
            if (ec) return false;
            continue;
        }
        std::ifstream input(marker);
        long long time = 0, closed = 0;
        for (std::string line; std::getline(input, line);) {
            if (line.starts_with("time=")) time = std::strtoll(line.c_str() + 5, nullptr, 10);
            if (line.starts_with("closed=")) closed = std::strtoll(line.c_str() + 7, nullptr, 10);
        }
        if (!input.eof() || input.bad() || time <= 0 || (closed < time && std::time(nullptr) - time < 900)) return false;
    }
    // A selected folder already contained sdmc when the choice was saved.
    // Do not turn a disconnected volume into a new empty profile.
    if (selected && !fs::is_directory(root / "sdmc", ec)) return false;
    if (!Recover(root) || !Recover(root / "sdmc")) return false;
    const auto legacy = root / ".mh4u-old";
    if (!fs::exists(legacy, ec)) return !ec;
    // Finish an interrupted pre-journal rollback before reusing incoming.
    const std::string zero(32, '0');
    const auto sd = root / "sdmc" / "Nintendo 3DS" / zero / zero;
    std::vector<Part> parts;
    for (const std::string title : {"00126300", "00126100"}) {
        const auto data = sd / "title/00040000" / title / "data";
        const auto ext = sd / "extdata/00000000" / ("0000" + title.substr(2, 4));
        for (const std::string name : {"data", "meta", "extdata"}) {
            const auto src = legacy / title / name;
            const auto dst = name == "extdata" ? ext : data / (name == "data" ? "00000001" : "00000001.metadata");
            if (fs::exists(src, ec)) parts.push_back({src, dst, root / ".mh4u-recovered" / title / name});
            if (ec) return false;
        }
    }
    return parts.empty() || save_journal::Install(root, parts, Text, [] { return true; });
}

// Retire a backup only if every hunter, system file and sidecar is represented.
inline bool Covers(const fs::path& previous, const fs::path& next) {
    std::error_code ec;
    for (fs::recursive_directory_iterator it(previous, ec), end; !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename().wstring();
        if (name != L"system" && !name.starts_with(L"user") && !name.starts_with(L"hfx")) continue;
        if (it->is_directory(ec)) continue;
        if (ec) return false;
        const auto n = it->file_size(ec);
        if (ec || (n && fs::file_size(next / it->path().lexically_relative(previous), ec) < n) || ec) return false;
    }
    return !ec;
}

template <class Finish>
bool Install(std::vector<Part>& parts, Finish finish, const fs::path& root = ".") {
    return save_journal::Install(root, parts, Text, finish);
}
}  // namespace save_io
