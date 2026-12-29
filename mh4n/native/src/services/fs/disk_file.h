// Derived from Azahar src/core/file_sys/disk_archive.cpp, src/core/file_sys/disk_archive.h,
// src/core/file_sys/archive_extsavedata.cpp and src/core/file_sys/errors.h at
// 5f3306d13cab40bbd5cf38f2cf3ae8b6e6eedca6 (GPL-2.0-or-later: each of them says "GPLv2 or any later
// version"): a file on the host opened for a save data or extdata archive (DiskFile: a read needs the read
// flag and a write the write flag, else "invalid open flags"; SetSize resizes and flushes; the delays
// are SaveDataDelayGenerator's) and the extdata file whose size cannot change (FixSizeDiskFile: SetSize
// refused, a write beyond the end is an error, a write at the end writes nothing, a write that crosses the
// end is cut there).
// Copyright 2014-2026 Citra Emulator Project / Azahar Emulator Project (disk_archive.cpp)
// Copyright 2014-2025 Citra Emulator Project / Azahar Emulator Project (disk_archive.h,
//   archive_extsavedata.cpp)
// Copyright 2016 Citra Emulator Project (errors.h)
//
// Save data and extdata (N1-13). Writes go to a private generation on
// the scheduler thread. Flush makes it durable. Only Close publishes it.
// A failed size query must never be treated as an empty file.
//  - Host failures, including partial writes and failed flushes, are reported to the game.
#pragma once

#include <memory>
#include <string>

#include "fs_types.h"
#include "host_files.h"

namespace mh4n::fs {

class DiskFile : public FileBackend {
public:
    DiskFile(std::shared_ptr<WritableFile> file, u32 mode) : file_(std::move(file)), mode_(mode) {}
    ~DiskFile() override;
    static bool Recover(const std::string& folder);
    static bool SyncOpen(const std::string& folder);

    // Mode bits: 0 read, 1 write, 2 create.
    bool CanRead() const { return (mode_ & 1) != 0; }
    bool CanWrite() const { return (mode_ & 2) != 0; }

    Result Read(u64 offset, std::size_t length, u8* buffer, std::size_t* read) override;
    Result Write(u64 offset, std::size_t length, bool flush, bool update_timestamp, const u8* buffer,
                 std::size_t* written) override;
    u64 GetSize() override { return file_->Size(&size_failed_); }
    bool SizeFailed() const override { return size_failed_; }
    virtual bool SetSize(u64 size);
    bool SetSessionSize(u64 size) override { return !CanWrite() || SetSize(size); }
    bool Close() override;
    bool Flush() override;
    bool ReadsOnSchedulerThread() const override { return true; }
    u64 GetReadDelayNs(std::size_t length) override { return SaveReadDelayNs(length); }

protected:
    std::shared_ptr<WritableFile> file_;
    u32 mode_;

private:
    bool Begin();
    void Discard();
    std::shared_ptr<WritableFile> original_;
    bool failed_ = false, size_failed_ = false;
};

// An extdata file: it never grows or shrinks.
class FixSizeDiskFile final : public DiskFile {
public:
    FixSizeDiskFile(std::shared_ptr<WritableFile> file, u32 mode) : DiskFile(std::move(file), mode), size_(file_->Size()) {}

    bool SetSessionSize(u64) override { return true; }  // only the session size changes
    bool SetSize(u64 size) override {
        (void)size;
        return false;
    }
    Result Write(u64 offset, std::size_t length, bool flush, bool update_timestamp, const u8* buffer,
                 std::size_t* written) override;

private:
    u64 size_;
};

}  // namespace mh4n::fs
