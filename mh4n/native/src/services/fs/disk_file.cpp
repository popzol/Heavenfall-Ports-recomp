// Derived from Azahar src/core/file_sys/disk_archive.cpp, src/core/file_sys/archive_extsavedata.cpp at
// 5f3306d13cab40bbd5cf38f2cf3ae8b6e6eedca6 (GPL-2.0-or-later: each says "GPLv2 or any later version");
// see the header of disk_file.
// Copyright 2014-2026 Citra Emulator Project / Azahar Emulator Project (disk_archive.cpp)
// Copyright 2014-2025 Citra Emulator Project / Azahar Emulator Project (archive_extsavedata.cpp)
#include "disk_file.h"

#include <algorithm>
#include <array>
#include <map>

#include "mh4n/log.h"

namespace mh4n::fs {

namespace {
constexpr const char* kLog = "Service.FS";

// Only the FS scheduler changes files. The live name always holds the last
// closed generation, including when the process dies during a resize or sync.
namespace disk = std::filesystem;
std::map<disk::path, DiskFile*> writers;
}

bool DiskFile::Recover(const std::string& folder) {
    std::error_code ec;
    for (disk::recursive_directory_iterator it(host::ToPath(folder), ec), end; !ec && it != end; it.increment(ec)) {
        if (!host::ToUtf8(it->path().filename()).starts_with(".mh4n-write-")) continue;
        const auto key = disk::absolute(it->path(), ec).lexically_normal();
        if (ec || (!writers.contains(key) && !disk::remove(it->path(), ec))) return false;
    }
    return !ec;
}

bool DiskFile::SyncOpen(const std::string& folder) {
    std::error_code ec;
    const auto root = disk::absolute(host::ToPath(folder), ec).lexically_normal();
    if (ec) return false;
    bool ok = true;
    for (const auto& [path, file] : writers) {
        const auto relative = path.lexically_relative(root);
        if (!relative.empty() && *relative.begin() != ".." && !file->Flush()) ok = false;
    }
    return ok;
}

bool DiskFile::Begin() {
    if (failed_ || size_failed_ || !CanWrite()) return false;
    if (original_) return true;
    if (!file_->StillCurrent()) return false;
    const auto path = host::ToPath(file_->Name());
    const auto tmp = path.parent_path() / host::ToPath(".mh4n-write-" + host::ToUtf8(path.filename()));
    std::error_code ec;
    const auto key = disk::absolute(tmp, ec).lexically_normal();
    const auto name = host::ToUtf8(tmp);
    if (ec || writers.contains(key) || !host::CreateEmptyFile(name)) return false;
    auto shadow = WritableFile::Open(name, true, nullptr);
    if (!shadow) {
        disk::remove(tmp, ec);
        return false;
    }
    writers.emplace(key, this);
    original_ = std::move(file_);
    file_ = std::move(shadow);
    bool error = false;
    const auto size = original_->Size(&error);
    if (error) return false;
    std::array<u8, 32768> buf;
    for (u64 pos = 0; pos < size;) {
        const auto n = static_cast<std::size_t>(std::min<u64>(size - pos, buf.size()));
        if (original_->ReadAt(pos, buf.data(), n, &error) != n || error ||
            file_->WriteAt(pos, buf.data(), n, &error) != n || error) return false;
        pos += n;
    }
    return true;
}

void DiskFile::Discard() {
    if (!original_) return;
    std::error_code ec;
    const auto tmp = host::ToPath(file_->Name());
    file_->Close();
    writers.erase(disk::absolute(tmp, ec).lexically_normal());
    disk::remove(tmp, ec);
    file_ = std::move(original_);
}

DiskFile::~DiskFile() {
    Discard();
}

Result DiskFile::Read(u64 offset, std::size_t length, u8* buffer, std::size_t* read) {
    *read = 0;
    if (size_failed_ || failed_) return kSaveAccessFailed;
    if (!CanRead()) {
        return kResultInvalidOpenFlags;
    }
    bool failed = false;
    *read = file_->ReadAt(offset, buffer, length, &failed);
    if (failed) {
        MH4N_LOG(Error, kLog, "a read of 0x{:X} bytes at 0x{:X} failed on the host", length, offset);
        return kSaveAccessFailed;
    }
    return kResultSuccess;
}

Result DiskFile::Write(u64 offset, std::size_t length, bool flush, bool update_timestamp, const u8* buffer,
                       std::size_t* written) {
    (void)update_timestamp;
    *written = 0;
    if (!CanWrite() || !file_->IsOpen()) {
        return kResultInvalidOpenFlags;
    }
    if (length == 0) return (!failed_ && (!flush || Flush())) ? kResultSuccess : kResultHostFailure;
    if (Begin()) {
        bool error = false;
        const auto n = file_->WriteAt(offset, buffer, length, &error);
        if (!error && n == length && (!flush || Flush())) {
            *written = n;
            return kResultSuccess;
        }
    }
    failed_ = true;
    return kResultHostFailure;
}

bool DiskFile::SetSize(u64 size) {
    if (Begin() && file_->Resize(size) && Flush()) return true;
    failed_ = true;
    return false;
}

bool DiskFile::Close() {
    if (!original_) return file_->Close() && !failed_;
    const bool current = original_->StillCurrent() && file_->StillCurrent();
    const bool closed = file_->Close();
    if (!original_->Close() || !closed || !current || failed_ || size_failed_ ||
        !host::Publish(file_->Name(), original_->Name())) {
        failed_ = true;
        MH4N_LOG(Error, kLog, "could not commit the save file");
    }
    Discard();
    return !failed_;
}

bool DiskFile::Flush() {
    if (!file_->Sync()) failed_ = true;
    return !failed_;
}

Result FixSizeDiskFile::Write(u64 offset, std::size_t length, bool flush, bool update_timestamp, const u8* buffer,
                              std::size_t* written) {
    *written = 0;
    if (offset > size_) {
        return kResultWriteBeyondEnd;
    }
    if (offset == size_) {
        return kResultSuccess;
    }
    if (length > size_ - offset) {
        length = static_cast<std::size_t>(size_ - offset);
    }
    return DiskFile::Write(offset, length, flush, update_timestamp, buffer, written);
}

}  // namespace mh4n::fs
