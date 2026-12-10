// Heavenfall for PC: GitHub's releases as the program reads them, the Android app's Java side in C++ (Version.java,
// ReleaseRules.java, ReleaseClient.java, Downloader.java). The program's own update (pc_updates.cpp) and the mod's
// (pc_home.cpp) both read releases through here, so both follow the same rules:
//
//   * a release is GitHub's releases/latest answer, or, when the API gives no usable answer (refused, rate limited,
//     offline, not a release), the release file attached to the latest release (the same JSON:
//     github.com/<repository>/releases/latest/download/<release file>);
//   * its tag is a version; each wanted file has exactly its name, a size above zero, a sha256: digest and an https
//     address under https://github.com/<repository>/releases/download/, with no dot segments (also percent-encoded), no
//     spaces, controls, backslashes, queries or fragments. Other files are left alone; a broken rule is a named
//     Refusal, never a partial release;
//   * the addresses fetched are https on api.github.com (the API) or on GitHub's release hosts (github.com and the
//     storage its downloads redirect to); redirects are followed by hand, each target checked;
//   * a download goes into <name>.part, goes on from there with an HTTP range, checks the size and the SHA-256 as the
//     bytes stream, and is renamed to its name only when both match: a file there under its name is a good one. It is
//     tried up to 4 times (a cut connection goes on from the part; a wrong file starts over).
//
// Test builds (CMake option MH4UHF_TEST_HOOKS, off in releases, whose bytes hold none of it): the environment's
// MH4UHF_TEST_API=<http://127.0.0.1:port> is a local test release, as the Android app's debug TestReleases:
// https://api.github.com/<rest> is fetched from <base>/api/<rest> and https://github.com/<rest> from <base>/github/<rest>
// (a folder such as work/android_app/round6/test_release served as it is). The rules and the checks do not change: only
// the place the bytes come from, and a redirect stays on the test host.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace pcrel {

// The app's repository (the one place the program names it; the editions table's app.repository is the same, which
// tests/pc_home_test.cpp checks)
inline constexpr const char* kAppRepository = "popzol/Heavenfall-Ports-recomp";
// How long a connection waits (milliseconds): the address resolved, the server connected. An offline start asks twice for
// the program's release and twice for the mod's (the API, then the release file), each waiting at most these
inline constexpr int kResolveTimeoutMs = 5000, kConnectTimeoutMs = 5000, kSendTimeoutMs = 15000, kReceiveTimeoutMs = 30000;

// ---- versions (Version.java): an optional lower-case v, then numbers separated by dots (at most 8 of at most 9 digits);
// trailing zero numbers do not count (1.2 is v1.2.0); blanks around are not part of it; anything else is no version
struct Version {
    std::vector<uint32_t> parts;  // without trailing zeros (at least one number)
    int compare(const Version& other) const;  // -1, 0, 1
    std::string text() const;                 // "1.2" for v1.2.0
};
bool version_parse(const std::string& text, Version* out);
bool version_valid(const std::string& text);
// Whether `latest` is newer than `current`: 1 yes, 0 no (equal or older), -1 when either is not a version
int version_newer(const std::string& latest, const std::string& current);
// Whether an update to `latest` is wanted: it is a version, newer than `current` or `current` is none
bool version_update_to(const std::string& latest, const std::string& current);

// ---- the rules (ReleaseRules.java)
enum class Refusal {
    none,
    bad_answer,  // not the JSON of a release
    bad_tag,     // the tag is not a version
    no_size,     // a wanted file without a size above zero
    no_digest,   // a wanted file without a sha256 digest
    bad_url,     // a wanted file's address is not the repository's own release download
    duplicate,   // two files with the same wanted name
    missing      // the release does not carry a file the program needs
};
const char* refusal_name(Refusal r);  // "bad_answer"... for the log

struct Asset {
    std::string name;
    int64_t size = 0;
    std::string sha256;  // 64 lower-case hex digits
    std::string url;
};

struct Release {
    std::string tag;
    Version version;
    std::vector<Asset> assets;  // the wanted (and optional) files it carries, in the answer's order
    const Asset* asset(const std::string& name) const;  // nullptr when it does not carry it
    bool has(const std::string& name) const { return asset(name) != nullptr; }
};

struct Parsed {
    Release release;
    Refusal refusal = Refusal::none;
    std::string detail;  // the file or the field that broke the rule
    bool ok() const { return refusal == Refusal::none; }
};

// The release in `json` of `repository` (owner/name) with the files named in `wanted` that it carries (a wanted name it
// lacks is no error here: require). A file named in `optional` that breaks a rule is left out as if it were not there.
Parsed parse(const std::string& json, const std::string& repository, const std::vector<std::string>& wanted,
             const std::vector<std::string>& optional = {});
// The release when it carries every named file, else Refusal::missing naming the first absent one
Parsed require(const Release& release, const std::vector<std::string>& names);
// The 64 lower-case hex digits of "sha256:<64 hex>", "" otherwise
std::string digest_hex(const std::string& digest);
bool url_ok(const std::string& url, const std::string& prefix, const std::string& name);
bool is_sha256(const std::string& s);
// A release file's name as the downloads take it: [A-Za-z0-9_.-]{1,96}
bool file_name_ok(const std::string& name);

std::string api_url(const std::string& repository);
std::string release_file_url(const std::string& repository, const std::string& release_file);

// ---- why a fetch or a download stopped (UpdateFailure.java, the network's part)
enum class Failure {
    none,
    network,            // the connection failed or was cut
    server,             // an HTTP error status (the detail: the status)
    untrusted_address,  // an address or a redirect off the lists
    bad_size,           // the file is not the size the release states
    bad_digest,         // the file does not match its SHA-256
    no_space,           // not enough free space
    cannot_write,       // a file could not be written
    cancelled
};
const char* failure_name(Failure f);

// ---- the client (ReleaseClient.java)
struct Answer {
    Release release;
    bool ok = false;
    bool via_release_file = false;   // it came from the release file, not the API
    Failure failure = Failure::none;  // when !ok: the network's reason, or
    Refusal refusal = Refusal::none;  //   the rules' (one of the two is set)
    std::string detail;
};
// The latest release of `repository` with the wanted (and optional) files it carries: the API, then the release file
Answer latest(const std::string& repository, const std::string& release_file, const std::vector<std::string>& wanted,
              const std::vector<std::string>& optional = {}, const std::atomic<bool>* cancel = nullptr);

// ---- the download (Downloader.java), up to 4 tries
using Progress = std::function<void(int64_t done, int64_t total)>;
struct Download {
    Failure failure = Failure::none;
    std::string detail;
    std::string path;  // the file, under its name (UTF-8), when ok
    int tries = 0;     // the requests it took (0: the file was there and good)
    bool ok() const { return failure == Failure::none; }
};
constexpr int kDownloadTries = 4;
constexpr int64_t kReserveBytes = 8LL << 20;  // free space left over after a download
// The file of `asset` in `dir` (UTF-8, made when missing): downloaded, gone on with from its .part, or found there good
Download download(const Asset& asset, const std::string& dir, const Progress& progress = nullptr,
                  const std::atomic<bool>* cancel = nullptr);
std::string part_of(const std::string& dir, const std::string& name);

// ---- hashing (Windows' own SHA-256, through CNG)
bool sha256_file(const std::string& path, std::string* hex);

// ---- addresses
// The address really fetched for a GitHub address (the test release's in a test build; else the same)
std::string fetch_url(const std::string& github_url);
// Whether this build reads MH4UHF_TEST_API (CMake's MH4UHF_TEST_HOOKS)
bool test_hooks();

}  // namespace pcrel
