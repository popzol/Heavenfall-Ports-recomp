// Derived from Azahar src/core/file_sys/disk_archive.cpp, src/core/file_sys/archive_extsavedata.cpp at
// 5f3306d13cab40bbd5cf38f2cf3ae8b6e6eedca6 (GPL-2.0-or-later: each says "GPLv2 or any later version");
// see the header of disk_file.
// Copyright 2014-2026 Citra Emulator Project / Azahar Emulator Project (disk_archive.cpp)
// Copyright 2014-2025 Citra Emulator Project / Azahar Emulator Project (archive_extsavedata.cpp)
#include "disk_file.h"

#include <algorithm>
#include <new>

#include "mh4n/log.h"

namespace mh4n::fs {

namespace {
constexpr const char* kLog = "Service.FS";

// Save writes run on the scheduler thread. Preserve only the bytes this request
// can overwrite, so a failed write cannot leave a new prefix on an old save.
struct PreviousBytes {
    u64 size = 0;
    std::size_t count = 0;
    std::unique_ptr<u8[]> bytes;

    bool Capture(WritableFile& file, u64 offset, u64 length) {
        bool failed = false;
        size = file.Size(&failed);
        if (failed) return false;
        if (offset >= size || length == 0) return true;
        const u64 overlap = std::min(length, size - offset);
        if (overlap > SIZE_MAX) return false;
        count = static_cast<std::size_t>(overlap);
        bytes.reset(new (std::nothrow) u8[count]);
        return bytes && file.ReadAt(offset, bytes.get(), count, &failed) == count && !failed;
    }

    void Restore(WritableFile& file, u64 offset) const {
        bool failed = false;
        const bool restored = file.WriteAt(offset, bytes.get(), count, &failed) == count && !failed;
        if (!restored || (file.Size() != size && !file.Resize(size)) || !file.Sync()) {
            MH4N_LOG(Error, kLog, "the host could not restore the previous save bytes");
        }
    }
};
}

Result DiskFile::Read(u64 offset, std::size_t length, u8* buffer, std::size_t* read) {
    *read = 0;
    if (!CanRead()) {
        return kResultInvalidOpenFlags;
    }
    bool failed = false;
    *read = file_->ReadAt(offset, buffer, length, &failed);
    if (failed) {
        MH4N_LOG(Error, kLog, "a read of 0x{:X} bytes at 0x{:X} failed on the host", length, offset);
        return kResultHostFailure;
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
    bool failed = false;
    PreviousBytes previous;
    if (!previous.Capture(*file_, offset, length)) return kResultHostFailure;
    *written = file_->WriteAt(offset, buffer, length, &failed);
    if (failed || *written != length) {
        MH4N_LOG(Error, kLog, "a write of 0x{:X} bytes at 0x{:X} stopped after 0x{:X} on the host", length, offset,
                 *written);
        if (*written) previous.Restore(*file_, offset);
        return kResultHostFailure;
    }
    if (flush && !file_->Sync()) {
        MH4N_LOG(Error, kLog, "the host could not make a flushed write durable");
        previous.Restore(*file_, offset);
        return kResultHostFailure;
    }
    return kResultSuccess;
}

bool DiskFile::SetSize(u64 size) {
    PreviousBytes previous;
    if (!previous.Capture(*file_, size, UINT64_MAX)) return false;
    if (!file_->Resize(size)) {
        MH4N_LOG(Error, kLog, "the host could not resize a file to 0x{:X} bytes", size);
        return false;
    }
    if (!file_->Sync()) {
        MH4N_LOG(Error, kLog, "the host could not make a resized file durable");
        previous.Restore(*file_, size);
        return false;
    }
    return true;
}

bool DiskFile::Close() {
    if (!file_->Close()) {
        MH4N_LOG(Error, kLog, "the host could not make a file durable when it was closed");
        return false;
    }
    return true;
}

bool DiskFile::Flush() {
    if (!file_->Sync()) {
        MH4N_LOG(Error, kLog, "the host could not flush a file");
        return false;
    }
    return true;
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
