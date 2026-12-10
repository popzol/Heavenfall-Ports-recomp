// heavenfall (B563): which of a game folder's dumps the PC's game folder screen takes (pc_look_at_folder), the same
// choice as the Android app's folder scan (DumpScan): of each kind and region the best copy, never simply the first
// one the folder lists, so that another version of the update, a copy cut short or an encrypted copy beside the right
// file never hides it. Plain C++17 that reads no file: the screen reads each file's facts, this picks
// (tests/pc_folder_pick_test.cpp).
#pragma once

#include <string>
#include <vector>

namespace pc_folder_pick {

// The ExeFS superblock hashes (the NCCH header's, at 0x1C0, as hex) of the updates Heavenfall plays: the American 1.3.0
// and the European 1.1.0 (the Android app's DumpScan and verify_files.cpp's KNOWN have the same)
constexpr const char* kUsaUpdateExefs = "12441523058b231b6dcd7d79945966f8f11df068319bf8b836ce31163d32cb06";
constexpr const char* kEurUpdateExefs = "d979af9d39ccdb69ca064e6cd833620a8d1dcd1883e00dc6bbd27248ecbe2712";

enum class Kind { Game, Update };

// What can be wrong with the best copy of a kind: nothing, cut short, encrypted, an update of other code
enum class Problem { None, Cut, Encrypted, OtherVersion };

struct Dump {
    std::string path;        // as found (UTF-8)
    std::string name;        // its file name, for the screen's sentence
    Kind kind = Kind::Game;
    int region = 0;          // 0 the American title, 1 the European one
    bool decrypted = true;   // the NCCH's no-crypto flag
    bool whole = true;       // the file holds the whole NCCH its header names: not a copy cut short
    std::string exefs;       // an update's ExeFS superblock hash, lower-case hex ("" for a game)
};

// What is wrong with a copy. An update's code decides alone, whatever its TMD's number says (a decryptor that rebuilds
// the CIA writes its own); a copy of other code is wrong whole or cut
inline Problem ProblemOf(const Dump& d) {
    if (!d.decrypted) return Problem::Encrypted;
    if (d.kind == Kind::Update && d.exefs != (d.region == 1 ? kEurUpdateExefs : kUsaUpdateExefs)) return Problem::OtherVersion;
    return d.whole ? Problem::None : Problem::Cut;
}

// Lower is better: usable, cut short, encrypted, other code
inline int Rank(const Dump& d) {
    switch (ProblemOf(d)) {
        case Problem::None: return 0;
        case Problem::Cut: return 1;
        case Problem::Encrypted: return 2;
        default: return 3;
    }
}

// The best copy of `kind` and `region` in `dumps` (the first of equals: sort them by name first); -1 for none
inline int Best(const std::vector<Dump>& dumps, Kind kind, int region) {
    int best = -1;
    for (int i = 0; i < static_cast<int>(dumps.size()); ++i) {
        if (dumps[i].kind != kind || dumps[i].region != region) continue;
        if (best < 0 || Rank(dumps[i]) < Rank(dumps[best])) best = i;
    }
    return best;
}

// A copy in a line of the log (log.txt): its name, size and what it is, and what is wrong with it
inline std::string LogLine(const Dump& d, unsigned long long size) {
    static const char* const kProblems[] = {"usable", "CUT SHORT", "ENCRYPTED", "ANOTHER VERSION"};
    std::string s = d.name + " (" + std::to_string(size) + " bytes): " + (d.kind == Kind::Game ? "game" : "update") +
                    (d.region == 1 ? " eur" : " usa") + (d.decrypted ? " decrypted" : " encrypted") +
                    (d.whole ? " whole" : " cut");
    if (d.kind == Kind::Update) s += ", code " + (d.exefs.empty() ? std::string("unknown") : d.exefs.substr(0, 16));
    return s + " -> " + kProblems[Rank(d)];
}

// The copy found at `path`, or null
inline const Dump* At(const std::vector<Dump>& dumps, const std::string& path) {
    for (const Dump& d : dumps)
        if (d.path == path) return &d;
    return nullptr;
}

}  // namespace pc_folder_pick
