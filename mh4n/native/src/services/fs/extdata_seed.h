// BEGIN heavenfall
// The files a program leaves for an extdata that does not exist yet. The game makes its extdata (FormatAsExtData: the
// folders user/ and boss/, the metadata) during its first boot, after the program has written the flag files it asks
// the game for (Heavenfall's hfoption and hfcheat); the game reads them once a session, so a file written afterwards
// would come a session late. The program leaves them in <extdata folder>/hf_seed/ instead, and the service copies each
// one into user/ as it makes it, before the game's first open of the archive. A file that is already in user/ stays as
// it is. The seed folder is taken away once it is applied (a game that deletes its extdata deletes the folder with it).
//
// Plain std::filesystem, no other header: host-tested by the program's tests (app_native/pc/tests/pc_home_test.cpp).
#pragma once

#include <filesystem>
#include <system_error>

namespace mh4n::fs {

inline constexpr const char* kExtDataSeedFolder = "hf_seed";

// Move each synced seed into place on the same filesystem. A failure leaves
// unapplied flags for another attempt. Existing game files always win.
inline int ApplyExtDataSeed(const std::filesystem::path& extdata) {
    namespace stdfs = std::filesystem;
    std::error_code ec;
    const stdfs::path seed = extdata / kExtDataSeedFolder;
    if (!stdfs::exists(seed, ec)) return ec ? -1 : 0;
    int copied = 0;
    stdfs::create_directories(extdata / "user", ec);
    if (ec) return -1;
    for (stdfs::directory_iterator it(seed, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) return -1;
        const stdfs::path to = extdata / "user" / it->path().filename();
        if (to.filename().string().starts_with(".") || stdfs::exists(to, ec)) {
            stdfs::remove(it->path(), ec);
        } else if (!ec) {
            stdfs::rename(it->path(), to, ec);
            ++copied;
        }
        if (ec) return -1;
    }
    if (ec || !stdfs::remove(seed, ec)) return -1;
    return copied;
}

}  // namespace mh4n::fs
// END heavenfall
