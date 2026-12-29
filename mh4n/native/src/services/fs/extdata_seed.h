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

// Copies the files of `<extdata>/hf_seed/` into `<extdata>/user/` (made if missing) unless they are there already, then
// takes the seed folder away. Returns how many files were copied. Errors are not the game's: a file that cannot be
// copied is left out, and the seed goes all the same.
inline int ApplyExtDataSeed(const std::filesystem::path& extdata) {
    namespace stdfs = std::filesystem;
    std::error_code ec;
    const stdfs::path seed = extdata / kExtDataSeedFolder;
    if (!stdfs::is_directory(seed, ec)) return 0;
    int copied = 0;
    stdfs::create_directories(extdata / "user", ec);
    for (const stdfs::directory_entry& entry : stdfs::directory_iterator(seed, ec)) {
        std::error_code each;
        if (!entry.is_regular_file(each)) continue;
        const stdfs::path to = extdata / "user" / entry.path().filename();
        if (stdfs::exists(to, each)) continue;
        if (stdfs::copy_file(entry.path(), to, stdfs::copy_options::none, each) && !each) copied++;
    }
    stdfs::remove_all(seed, ec);
    return copied;
}

}  // namespace mh4n::fs
// END heavenfall
