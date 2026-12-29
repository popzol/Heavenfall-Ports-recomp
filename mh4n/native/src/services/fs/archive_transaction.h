#pragma once

#include "host_files.h"
#include "save_journal.h"

namespace mh4n::fs {

// Stage only the entries being created or replaced. Existing extdata,
// including the original seed, stays intact until commit.
class ArchiveTransaction {
public:
    using FilePath = std::filesystem::path;
    explicit ArchiveTransaction(const std::string& volume) : root(host::ToPath(volume)), stage(root / ".mh4n-new") {}

    bool Prepare() {
        if (!save_journal::Recover(root)) return false;
        return save_journal::Clear(stage) && save_journal::Parents(stage);
    }

    bool Directory(const FilePath& live) {
        return save_journal::Parents(Add(live));
    }

    bool File(const FilePath& live, std::span<const u8> bytes) {
        return host::WriteFileDurably(host::ToUtf8(Add(live)), bytes.data(), bytes.size());
    }

    FilePath Staged(const FilePath& live) const {
        for (const auto& part : parts) if (part.live == live) return part.staged;
        return live;
    }

    bool Commit() {
        auto write = [](const FilePath& path, const std::string& data) {
            return host::WriteFileDurably(host::ToUtf8(path), data.data(), data.size());
        };
        if (!host::SyncDirectoryTree(host::ToUtf8(stage)) ||
            !save_journal::Install(root, parts, write, [] { return true; })) return false;
        // Only the empty staging directory remains. If it is busy,
        // Prepare clears it before the next operation.
        std::error_code ec;
        std::filesystem::remove(stage, ec);
        return true;
    }

private:
    FilePath Add(const FilePath& live) {
        const auto id = std::to_string(parts.size());
        parts.push_back({stage / id, live, root / ".mh4n-prior" / id});
        return stage / id;
    }
    FilePath root, stage;
    std::vector<save_journal::Part> parts;
};

}  // namespace mh4n::fs
