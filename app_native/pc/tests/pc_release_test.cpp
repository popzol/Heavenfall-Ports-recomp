// Host tests of pc_release.cpp (GitHub's releases for the PC program): the version rules (VersionTest.java's cases), the
// release rules (ReleaseRulesTest.java's), and the client and the download against a local server (test_server.h) through
// the test hooks: the API and the release file, resuming a cut download, a server without ranges, a wrong file tried
// again and refused, errors worth another try and those not, redirects, a cancel. Plain C++17, no framework; Windows
// only (WinHTTP, CNG). Build and run: app_native/pc/tests/run_tests.sh
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "test_server.h"
#include "../pc_release.h"

namespace fs = std::filesystem;
using namespace pcrel;

static int failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
            ++failures;                                                                \
        }                                                                              \
    } while (0)

// ---- ReleaseRulesTest's helpers (Support.java)
static const std::string REPO = "popzol/4u-heavenfall-mod-beta";
static const std::string SET = "HeavenfallBeta-android-USA.hfpatch";
static const std::string SET_XX = "HeavenfallBeta-android-USA-XX.hfpatch";
static const std::string SHARED = "HeavenfallBeta-3ds-shared.hfpack";
static const std::vector<std::string> WANTED = {SET, SET_XX, SHARED};

static std::string sha(char c) { return std::string(64, c); }
static std::string url(const std::string& repo, const std::string& tag, const std::string& name) {
    return "https://github.com/" + repo + "/releases/download/" + tag + "/" + name;
}
// One asset of a release answer; a field passed as nullptr is left out (size and digest are written as given: JSON)
static std::string asset(const std::string& name, const char* size, const char* digest, const char* u) {
    std::string s = "{\"name\": \"" + name + "\"";
    if (size) s += std::string(", \"size\": ") + size;
    if (digest) s += std::string(", \"digest\": ") + digest;
    if (u) s += std::string(", \"browser_download_url\": \"") + u + "\"";
    return s + "}";
}
static std::string goodAsset(const std::string& repo, const std::string& tag, const std::string& name, long long size, char c) {
    const std::string d = "\"sha256:" + sha(c) + "\"", u = url(repo, tag, name);
    return asset(name, std::to_string(size).c_str(), d.c_str(), u.c_str());
}
static std::string release(const std::string& tag, const std::vector<std::string>& assets) {
    std::string s = "{\"tag_name\": \"" + tag + "\", \"body\": \"notes\", \"assets\": [";
    for (size_t i = 0; i < assets.size(); i++) s += (i ? ", " : "") + assets[i];
    return s + "]}";
}
static Parsed parseIt(const std::string& json) { return parse(json, REPO, WANTED); }
static Refusal refusal(const std::string& json) {
    Parsed p = parseIt(json);
    if (p.ok()) std::printf("  (must be refused: %s)\n", json.c_str());
    return p.refusal;
}
static std::string setWith(const char* size, const char* digest, const char* u) { return asset(SET, size, digest, u); }

static void versions() {
    Version a, b;
    // a tag without the "v" the releases sometimes lack is still a version
    CHECK(version_parse("v1.2.3", &a) && version_parse("1.2.3", &b) && a.compare(b) == 0);
    CHECK(a.text() == "1.2.3");
    // comparing as text would call 1.9 newer than 1.10
    CHECK(version_newer("1.10", "1.9") == 1);
    CHECK(version_newer("v0.2.10", "0.2.9") == 1);
    CHECK(version_newer("0.2.9", "0.2.10") == 0);
    // trailing zeros do not count: no update loop between 1.2 and v1.2.0
    CHECK(version_newer("1.2.0", "1.2") == 0);
    CHECK(version_newer("1.2", "v1.2.0.0") == 0);
    CHECK(version_newer("1.2.1", "1.2") == 1);
    CHECK(version_newer("1.2", "1.2.1") == 0);
    CHECK(version_parse("v1.2.0", &a) && a.text() == "1.2");
    // anything that is not numbers and dots does not parse
    for (const char* bad : {"", "v", "latest", "1..2", "1.2.", ".1", "1.2-beta", "V1.2", "vv1", "1.a", "1234567890",
                            "1.2.3.4.5.6.7.8.9", "1 2", "-1", "+1"})
        if (version_valid(bad)) std::printf("  (parsed: %s)\n", bad), ++failures;
    CHECK(!version_valid(std::string("1.2\0", 4)));
    // blanks around are not part of it
    CHECK(version_valid(" v1.0\n"));
    CHECK(version_parse(" v1.0\r\n", &a) && version_parse("1", &b) && a.compare(b) == 0);
    // a version not understood is -1, never "not newer"
    CHECK(version_newer("junk", "1.0") == -1);
    CHECK(version_newer("1.0", "junk") == -1);
    // an installed version nobody understands is updated over; a latest nobody understands never is
    CHECK(version_update_to("1.0", "junk"));
    CHECK(version_update_to("1.0", ""));
    CHECK(!version_update_to("junk", "1.0"));
    CHECK(!version_update_to("1.0", "1.0"));
}

static void rules() {
    {  // a good release
        Parsed r = parseIt(release("v0.2.3", {goodAsset(REPO, "v0.2.3", SET, 1000, 'a'), goodAsset(REPO, "v0.2.3", SHARED, 5000, 'b')}));
        CHECK(r.ok());
        CHECK(r.release.tag == "v0.2.3");
        CHECK(r.release.version.text() == "0.2.3");
        CHECK(r.release.asset(SET) && r.release.asset(SET)->size == 1000);
        CHECK(r.release.asset(SET) && r.release.asset(SET)->sha256 == sha('a'));
        CHECK(r.release.has(SHARED));
        CHECK(!r.release.has(SET_XX));  // (not in the release, not invented)
    }
    // a tag without the v is a release; one that is no version is refused by name
    CHECK(parseIt(release("0.2.3", {goodAsset(REPO, "0.2.3", SET, 1, 'a')})).ok());
    CHECK(refusal(release("latest", {})) == Refusal::bad_tag);
    CHECK(refusal(release("v1.2-beta", {})) == Refusal::bad_tag);
    // an answer that is not a release at all
    CHECK(refusal("<html>rate limited</html>") == Refusal::bad_answer);
    CHECK(refusal("[]") == Refusal::bad_answer);
    CHECK(refusal("{\"assets\": []}") == Refusal::bad_answer);
    CHECK(refusal("{\"tag_name\": 5, \"assets\": []}") == Refusal::bad_answer);
    CHECK(refusal("{\"tag_name\": \"v1\"}") == Refusal::bad_answer);
    CHECK(refusal("") == Refusal::bad_answer);
    {  // without a digest the download cannot be checked: absent, null, another algorithm, short or non-hex
        const std::string u = url(REPO, "v1", SET);
        const std::string sha1 = "\"sha1:" + sha('a') + "\"", short_ = "\"sha256:" + sha('a').substr(1) + "\"",
                          nonhex = "\"sha256:" + sha('a').substr(1) + "g\"";
        CHECK(refusal(release("v1", {setWith("10", nullptr, u.c_str())})) == Refusal::no_digest);
        CHECK(refusal(release("v1", {setWith("10", "null", u.c_str())})) == Refusal::no_digest);
        CHECK(refusal(release("v1", {setWith("10", sha1.c_str(), u.c_str())})) == Refusal::no_digest);
        CHECK(refusal(release("v1", {setWith("10", short_.c_str(), u.c_str())})) == Refusal::no_digest);
        CHECK(refusal(release("v1", {setWith("10", nonhex.c_str(), u.c_str())})) == Refusal::no_digest);
        CHECK(refusal(release("v1", {setWith("10", "12", u.c_str())})) == Refusal::no_digest);
    }
    {  // a digest in capitals is the same digest
        const std::string u = url(REPO, "v1", SET), d = "\"sha256:" + sha('A') + "\"";
        Parsed r = parseIt(release("v1", {setWith("10", d.c_str(), u.c_str())}));
        CHECK(r.ok() && r.release.asset(SET) && r.release.asset(SET)->sha256 == sha('a'));
    }
    {  // no size, a zero size, a size as text or with a fraction cannot bound a download
        const std::string u = url(REPO, "v1", SET), d = "\"sha256:" + sha('a') + "\"";
        for (const char* size : {static_cast<const char*>(nullptr), "0", "-5", "\"10\"", "1.5", "null"})
            if (refusal(release("v1", {setWith(size, d.c_str(), u.c_str())})) != Refusal::no_size)
                std::printf("  (size %s)\n", size ? size : "absent"), ++failures;
    }
    {  // the address must be this repository's own release download on github.com over https, ending in the name
        const std::string d = "\"sha256:" + sha('a') + "\"";
        const std::string bad[] = {
            "https://evil.example/popzol/4u-heavenfall-mod-beta/releases/download/v1/" + SET,
            "http://github.com/" + REPO + "/releases/download/v1/" + SET,
            "https://github.com.evil.example/" + REPO + "/releases/download/v1/" + SET,
            "https://github.com@evil.example/" + REPO + "/releases/download/v1/" + SET,
            "https://github.com/other/repo/releases/download/v1/" + SET,
            "https://github.com/" + REPO + "2/releases/download/v1/" + SET,
            "https://github.com/" + REPO + "/releases/latest/" + SET,
            "https://github.com/" + REPO + "/releases/download/v1/../../x/" + SET,
            "https://github.com/" + REPO + "/releases/download/v1/%2e%2e/" + SET,
            "https://github.com/" + REPO + "/releases/download/v1/other.hfpatch",
            "https://github.com/" + REPO + "/releases/download/v1/" + SET + "?x=1",
            "https://github.com/" + REPO + "/releases/download/v1/ " + SET,
            "https://objects.githubusercontent.com/" + SET,
            "",
        };
        for (const std::string& u : bad)
            if (refusal(release("v1", {setWith("10", d.c_str(), u.c_str())})) != Refusal::bad_url)
                std::printf("  (url %s)\n", u.c_str()), ++failures;
        CHECK(refusal(release("v1", {setWith("10", d.c_str(), nullptr)})) == Refusal::bad_url);
    }
    {  // another repository's files are not taken
        const std::string json = release("v1", {goodAsset("popzol/4u-heavenfall-mod", "v1", SET, 10, 'a')});
        CHECK(refusal(json) == Refusal::bad_url);
        CHECK(parse(json, "popzol/4u-heavenfall-mod", WANTED).ok());
    }
    // a file with a near name is not the wanted one: it is left alone, so the wanted one is simply missing
    for (const std::string& name : {std::string("heavenfallbeta-android-USA.hfpatch"), SET + ".sha256", "x" + SET,
                                    std::string("HeavenfallBeta-android-EUR.hfpatch"), SET + " ",
                                    std::string("HeavenfallBeta-android-USA-xx.hfpatch")}) {
        Parsed r = parseIt(release("v1", {goodAsset(REPO, "v1", name, 10, 'a')}));
        CHECK(r.ok());
        CHECK(r.release.asset(SET) == nullptr);
        CHECK(!r.release.has(name));
        Parsed need = require(r.release, {SET});
        CHECK(need.refusal == Refusal::missing && need.detail == SET);
    }
    {  // files the program does not want are not judged
        Parsed r = parseIt(release("v1", {asset("notes.txt", nullptr, nullptr, nullptr),
                                          asset("Heavenfall-android.apk", "0", "null", "http://x"), goodAsset(REPO, "v1", SET, 10, 'a')}));
        CHECK(r.ok() && r.release.has(SET));
    }
    {  // two files with the wanted name: refused
        Parsed r = parseIt(release("v1", {goodAsset(REPO, "v1", SET, 10, 'a'), goodAsset(REPO, "v1", SET, 10, 'b')}));
        CHECK(r.refusal == Refusal::duplicate && r.detail == SET);
    }
    {  // the refusal names the broken file; no partial release
        const std::string u = url(REPO, "v1", SHARED);
        Parsed r = parseIt(release("v1", {goodAsset(REPO, "v1", SET, 10, 'a'), asset(SHARED, "10", nullptr, u.c_str())}));
        CHECK(r.refusal == Refusal::no_digest && r.detail == SHARED);
        CHECK(r.release.assets.empty());
    }
    {  // the release file of the fallback has the same shape and rules
        Parsed r = parseIt("{\"tag_name\": \"0.3\", \"body\": \"\", \"assets\": [" + goodAsset(REPO, "0.3", SET, 77, 'c') + "]}");
        CHECK(r.ok() && r.release.asset(SET) && r.release.asset(SET)->size == 77);
    }
    {  // an optional file that breaks a rule is left out; a good one is taken; twice (once good, once not): neither
        const std::string u = url(REPO, "v1", "build.json");
        Parsed r = parse(release("v1", {goodAsset(REPO, "v1", SET, 10, 'a'), asset("build.json", "10", nullptr, u.c_str())}), REPO,
                         {SET}, {"build.json"});
        CHECK(r.ok() && r.release.has(SET) && !r.release.has("build.json"));
        r = parse(release("v1", {goodAsset(REPO, "v1", "build.json", 10, 'a')}), REPO, {SET}, {"build.json"});
        CHECK(r.ok() && r.release.has("build.json"));
        r = parse(release("v1", {goodAsset(REPO, "v1", "build.json", 10, 'a'), asset("build.json", "10", nullptr, u.c_str())}), REPO,
                  {SET}, {"build.json"});
        CHECK(r.ok() && !r.release.has("build.json"));
    }
    CHECK(file_name_ok(SET) && !file_name_ok("a/b") && !file_name_ok("..\\x") && !file_name_ok(""));
}

// ---- the network, against the local server
static std::string Slurp(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream all;
    all << in.rdbuf();
    return all.str();
}
static void Spit(const fs::path& p, const std::string& s) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << s;
}
static std::string Hex(const std::string& data, const fs::path& scratch) {
    Spit(scratch, data);
    std::string h;
    sha256_file(scratch.string(), &h);
    return h;
}
static std::string Body(size_t n, unsigned seed) {
    std::string s(n, '\0');
    for (size_t i = 0; i < n; i++) s[i] = static_cast<char>((i * 131 + seed * 7 + (i >> 9)) & 0xff);
    return s;
}

static void network(const fs::path& work) {
    CHECK(test_hooks());
    TestServer server;
    _putenv_s("MH4UHF_TEST_API", server.base().c_str());
    CHECK(fetch_url("https://api.github.com/repos/a/b/releases/latest") == server.base() + "/api/repos/a/b/releases/latest");
    CHECK(fetch_url("https://github.com/a/b/x") == server.base() + "/github/a/b/x");
    {  // the hash of a known text
        std::string h;
        Spit(work / "abc.txt", "abc");
        CHECK(sha256_file((work / "abc.txt").string(), &h) && h == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    }
    const std::string api = "/api/repos/" + REPO + "/releases/latest";
    const std::string file = "/github/" + REPO + "/releases/latest/download/HeavenfallBeta-android-release.json";
    const std::string good = release("v0.3.3", {goodAsset(REPO, "v0.3.3", SET, 10, 'a')});
    {  // the API's answer
        server.route(api).body = good;
        Answer a = latest(REPO, "HeavenfallBeta-android-release.json", WANTED);
        CHECK(a.ok && !a.via_release_file && a.release.tag == "v0.3.3" && a.release.has(SET));
        CHECK(server.snapshot(file).requests == 0);
    }
    {  // the API refuses (rate limited): the release file
        server.clear();
        server.route(api).status = 403;
        server.route(file).body = good;
        Answer a = latest(REPO, "HeavenfallBeta-android-release.json", WANTED);
        CHECK(a.ok && a.via_release_file && a.release.has(SET));
    }
    {  // the API's answer is no release (an HTML page): the release file
        server.clear();
        server.route(api).body = "<html>busy</html>";
        server.route(file).body = good;
        CHECK(latest(REPO, "HeavenfallBeta-android-release.json", WANTED).ok);
    }
    {  // both fail: the last one is the answer (its status); both broken: the rule's refusal
        server.clear();
        server.route(api).status = 500;
        server.route(file).status = 404;
        Answer a = latest(REPO, "HeavenfallBeta-android-release.json", WANTED);
        CHECK(!a.ok && a.via_release_file && a.failure == Failure::server && a.detail == "404");
        server.clear();
        const std::string other = release("v1", {goodAsset("someone/else", "v1", SET, 10, 'a')});
        server.route(api).body = other;
        server.route(file).body = other;
        a = latest(REPO, "HeavenfallBeta-android-release.json", WANTED);
        CHECK(!a.ok && a.refusal == Refusal::bad_url && a.detail == SET);
    }
    {  // nothing listens: the network's failure
        server.clear();
        _putenv_s("MH4UHF_TEST_API", "http://127.0.0.1:1");
        Answer a = latest(REPO, "HeavenfallBeta-android-release.json", WANTED);
        CHECK(!a.ok && a.failure == Failure::network);
        _putenv_s("MH4UHF_TEST_API", server.base().c_str());
    }

    // downloads
    const std::string data = Body(300000, 1);
    const std::string hex = Hex(data, work / "scratch.bin");
    const std::string dl = "/github/" + REPO + "/releases/download/v1/" + SET;
    Asset a{SET, static_cast<int64_t>(data.size()), hex, url(REPO, "v1", SET)};
    const fs::path dir = work / "downloads";
    const fs::path target = dir / SET, part = dir / (SET + ".part");
    auto reset = [&] {
        server.clear();
        std::error_code ec;
        fs::remove_all(dir, ec);
    };
    {  // a whole download: the file under its name, no part left, the progress to the end
        reset();
        server.route(dl).body = data;
        int64_t last = 0;
        Download d = download(a, dir.string(), [&](int64_t done, int64_t total) { last = done == total ? done : last; });
        CHECK(d.ok() && d.tries == 1 && Slurp(target) == data && !fs::exists(part) && last == a.size);
        // there and good: nothing asked
        d = download(a, dir.string());
        CHECK(d.ok() && d.tries == 0 && server.snapshot(dl).requests == 1);
    }
    {  // a cut connection: the next try goes on from the part with a range
        reset();
        TestRoute& r = server.route(dl);
        r.body = data;
        r.cuts = {100000};
        Download d = download(a, dir.string());
        const TestRoute seen = server.snapshot(dl);
        CHECK(d.ok() && d.tries == 2 && Slurp(target) == data);
        CHECK(seen.range_asked.size() == 2 && seen.range_asked[0] == -1 && seen.range_asked[1] > 0);
    }
    {  // a part left by an earlier run: gone on from at once
        reset();
        fs::create_directories(dir);
        Spit(part, data.substr(0, 1234));
        server.route(dl).body = data;
        Download d = download(a, dir.string());
        const TestRoute seen = server.snapshot(dl);
        CHECK(d.ok() && d.tries == 1 && Slurp(target) == data && seen.range_asked.size() == 1 && seen.range_asked[0] == 1234);
    }
    {  // a server that does not honour ranges: the whole file again
        reset();
        TestRoute& r = server.route(dl);
        r.body = data;
        r.cuts = {50000};
        r.ranges = false;
        Download d = download(a, dir.string());
        CHECK(d.ok() && d.tries == 2 && Slurp(target) == data);
    }
    {  // a part that is not the start of the file: the digest refuses it and the next try starts over
        reset();
        fs::create_directories(dir);
        Spit(part, std::string(5000, 'x'));
        server.route(dl).body = data;
        Download d = download(a, dir.string());
        const TestRoute seen = server.snapshot(dl);
        CHECK(d.ok() && d.tries == 2 && Slurp(target) == data && seen.range_asked[1] == -1);
    }
    {  // another file than the release states: tried 4 times, then refused, nothing left
        reset();
        server.route(dl).body = Body(data.size(), 2);
        Download d = download(a, dir.string());
        CHECK(!d.ok() && d.failure == Failure::bad_digest && d.tries == kDownloadTries);
        CHECK(server.snapshot(dl).requests == kDownloadTries && !fs::exists(target) && !fs::exists(part));
    }
    {  // another size: refused as such
        reset();
        server.route(dl).body = data.substr(0, 1000);
        Download d = download(a, dir.string());
        CHECK(!d.ok() && d.failure == Failure::bad_size && !fs::exists(target));
    }
    {  // a missing file (404) is not worth another try; a passing server error is
        reset();
        server.route(dl).status = 404;
        Download d = download(a, dir.string());
        CHECK(!d.ok() && d.failure == Failure::server && d.detail == "404" && d.tries == 1);
        reset();
        TestRoute& r = server.route(dl);
        r.body = data;
        r.errors = {500, 503};
        d = download(a, dir.string());
        CHECK(d.ok() && d.tries == 3 && Slurp(target) == data);
    }
    {  // a redirect on the test host is followed; one off it is not
        reset();
        const std::string there = "/github/storage/" + SET;
        server.route(dl).location = server.base() + there;
        server.route(there).body = data;
        Download d = download(a, dir.string());
        CHECK(d.ok() && Slurp(target) == data);
        reset();
        server.route(dl).location = "http://example.com/" + SET;
        d = download(a, dir.string());
        CHECK(!d.ok() && d.failure == Failure::untrusted_address && d.tries == 1);
        reset();
        server.route(dl).location = "/github/storage/" + SET;  // (a target on the same host, without it)
        server.route(there).body = data;
        d = download(a, dir.string());
        CHECK(d.ok() && Slurp(target) == data);
    }
    {  // an address off GitHub's never reaches the network; a name that is not a file's either
        reset();
        Asset off = a;
        off.url = "https://evil.example/" + SET;
        CHECK(download(off, dir.string()).failure == Failure::untrusted_address);
        Asset named = a;
        named.name = "../" + SET;
        CHECK(download(named, dir.string()).failure == Failure::untrusted_address);
    }
    {  // a cancel stops it, the part kept
        reset();
        TestRoute& r = server.route(dl);
        r.body = data;
        std::atomic<bool> cancel{false};
        Download d = download(a, dir.string(), [&](int64_t done, int64_t) { if (done > 60000) cancel = true; }, &cancel);
        CHECK(!d.ok() && d.failure == Failure::cancelled && !fs::exists(target));
    }
    _putenv_s("MH4UHF_TEST_API", "");
}

// An offline start asks the API and the release file for the program's release and for the mod's, each waiting for the
// address and the connection: the longest wait of all four stays short (the audit's F13: it was about a minute)
static void timeouts() {
    const int longest_connection = pcrel::kResolveTimeoutMs + pcrel::kConnectTimeoutMs;
    CHECK(longest_connection <= 10000);
    CHECK(4 * longest_connection <= 40000);
    CHECK(pcrel::kSendTimeoutMs <= 30000 && pcrel::kReceiveTimeoutMs <= 60000);
}

int main(int argc, char** argv) {
    const fs::path work = fs::path(argc > 1 ? argv[1] : "pc_release_work");
    std::error_code ec;
    fs::remove_all(work, ec);  // (this test's own folder)
    fs::create_directories(work);
    versions();
    rules();
    timeouts();
    network(work);
    std::printf("pc_release_test: %d failed\n", failures);
    return failures;
}
