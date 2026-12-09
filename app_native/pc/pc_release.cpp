// Heavenfall for PC: GitHub's releases (pc_release.h). The JSON is read by Heavenfall's strict reader
// (heavenfall/c/json.c, the same the applier ships with); the network is WinHTTP (the system's TLS and proxy settings)
// and the hashing Windows' own SHA-256 (CNG), as pc_builder.cpp's downloads.
#include "pc_release.h"

#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>
#include <io.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <thread>

extern "C" {
#include "json.h"
}

namespace pcrel {

namespace {

namespace fs = std::filesystem;

std::wstring Wide(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}
std::string Narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
fs::path PathOf(const std::string& utf8) { return fs::path(Wide(utf8)); }

std::string Lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
bool StartsWith(const std::string& s, const std::string& p) { return s.size() >= p.size() && s.compare(0, p.size(), p) == 0; }
bool EndsWith(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}
bool Contains(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }
bool Cancelled(const std::atomic<bool>* cancel) { return cancel != nullptr && cancel->load(); }

// ---- JSON: the tokens of a text, and its fields read strictly (a field has the type asked, or it is absent)
struct Doc {
    const std::string& text;
    std::vector<JsonTok> toks;
    int count = 0;
    explicit Doc(const std::string& t) : text(t) {
        // (a token per value: at most about one per two bytes; tried small first, grown when it does not fit)
        for (size_t cap = 512;; cap *= 4) {
            toks.resize(cap);
            count = json_parse(text.data(), text.size(), toks.data(), static_cast<int>(cap));
            if (count != JSON_E_TOKENS || cap > text.size()) break;
        }
    }
    bool ok() const { return count > 0; }
    int find(int obj, const char* key) const { return json_find(text.data(), toks.data(), obj, key); }
    bool string(int obj, const char* key, std::string* out) const {
        const int t = find(obj, key);
        if (t < 0 || toks[t].type != JT_STRING) return false;
        const std::string raw = text.substr(static_cast<size_t>(toks[t].start), static_cast<size_t>(toks[t].end - toks[t].start));
        if (raw.find("\\u0000") != std::string::npos) return false;  // (a NUL inside: no name or version of a release)
        // (json_string wants room for its longest piece and the NUL beyond the text: never longer than the raw text)
        std::vector<char> buf(raw.size() + 8);
        if (json_string(text.data(), &toks[t], buf.data(), buf.size()) < 0) return false;
        out->assign(buf.data());
        return true;
    }
    // A JSON number without fraction or sign that fits an int64
    bool integer(int obj, const char* key, int64_t* out) const {
        const int t = find(obj, key);
        uint64_t v = 0;
        if (t < 0 || toks[t].type != JT_PRIM || json_uint(text.data(), &toks[t], &v) < 0 || v > INT64_MAX) return false;
        *out = static_cast<int64_t>(v);
        return true;
    }
};

Parsed Refused(Refusal r, const std::string& detail) {
    Parsed p;
    p.refusal = r;
    p.detail = detail;
    return p;
}

// Checks the asset at token `o` named `name` and adds it to `found`; the refusal when a rule is broken
Refusal Take(const Doc& d, int o, const std::string& name, const std::string& prefix, std::vector<Asset>* found) {
    for (const Asset& a : *found)
        if (a.name == name) return Refusal::duplicate;
    std::string digest, url;
    const std::string sha = d.string(o, "digest", &digest) ? digest_hex(digest) : "";
    if (sha.empty()) return Refusal::no_digest;
    int64_t size = 0;
    if (!d.integer(o, "size", &size) || size <= 0) return Refusal::no_size;
    if (!d.string(o, "browser_download_url", &url) || !url_ok(url, prefix, name)) return Refusal::bad_url;
    found->push_back(Asset{name, size, sha, url});
    return Refusal::none;
}

}  // namespace

// ---- versions -------------------------------------------------------------------------------------

bool version_parse(const std::string& text, Version* out) {
    constexpr int kMaxParts = 8, kMaxDigits = 9;
    size_t at = 0, end = text.size();
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };
    while (at < end && space(text[at])) at++;
    while (end > at && space(text[end - 1])) end--;
    if (at < end && text[at] == 'v') at++;
    std::vector<uint32_t> parts;
    for (;;) {
        uint64_t value = 0;
        int digits = 0;
        while (at < end && text[at] >= '0' && text[at] <= '9') {
            value = value * 10 + static_cast<uint64_t>(text[at++] - '0');
            if (++digits > kMaxDigits) return false;
        }
        if (digits == 0 || static_cast<int>(parts.size()) >= kMaxParts) return false;
        parts.push_back(static_cast<uint32_t>(value));
        if (at < end && text[at] == '.') {
            at++;
            continue;
        }
        break;
    }
    if (at != end) return false;
    while (parts.size() > 1 && parts.back() == 0) parts.pop_back();
    if (out != nullptr) out->parts = parts;
    return true;
}

bool version_valid(const std::string& text) { return version_parse(text, nullptr); }

int Version::compare(const Version& other) const {
    const size_t common = std::min(parts.size(), other.parts.size());
    for (size_t i = 0; i < common; i++)
        if (parts[i] != other.parts[i]) return parts[i] > other.parts[i] ? 1 : -1;
    return parts.size() == other.parts.size() ? 0 : parts.size() > other.parts.size() ? 1 : -1;
}

std::string Version::text() const {
    std::string s;
    for (size_t i = 0; i < parts.size(); i++) s += (i ? "." : "") + std::to_string(parts[i]);
    return s;
}

int version_newer(const std::string& latest, const std::string& current) {
    Version a, b;
    if (!version_parse(latest, &a) || !version_parse(current, &b)) return -1;
    return a.compare(b) > 0 ? 1 : 0;
}

bool version_update_to(const std::string& latest, const std::string& current) {
    Version a, b;
    if (!version_parse(latest, &a)) return false;
    return !version_parse(current, &b) || a.compare(b) > 0;
}

// ---- the rules ------------------------------------------------------------------------------------

const char* refusal_name(Refusal r) {
    switch (r) {
        case Refusal::none: return "none";
        case Refusal::bad_answer: return "bad_answer";
        case Refusal::bad_tag: return "bad_tag";
        case Refusal::no_size: return "no_size";
        case Refusal::no_digest: return "no_digest";
        case Refusal::bad_url: return "bad_url";
        case Refusal::duplicate: return "duplicate";
        case Refusal::missing: return "missing";
    }
    return "?";
}

const Asset* Release::asset(const std::string& name) const {
    for (const Asset& a : assets)
        if (a.name == name) return &a;
    return nullptr;
}

bool is_sha256(const std::string& s) {
    if (s.size() != 64) return false;
    for (char c : s)
        if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
    return true;
}

bool file_name_ok(const std::string& name) {
    if (name.empty() || name.size() > 96) return false;
    for (char c : name)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '-')) return false;
    return true;
}

std::string digest_hex(const std::string& digest) {
    if (!StartsWith(digest, "sha256:")) return "";
    const std::string hex = digest.substr(7);
    return is_sha256(hex) ? Lower(hex) : "";
}

bool url_ok(const std::string& url, const std::string& prefix, const std::string& name) {
    if (!StartsWith(url, prefix) || !EndsWith(url, "/" + name)) return false;
    if (url.find("..") != std::string::npos) return false;
    const std::string lower = Lower(url);
    if (lower.find("%2e") != std::string::npos || lower.find("%2f") != std::string::npos || lower.find("%5c") != std::string::npos)
        return false;
    for (char ch : url) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c <= ' ' || c == 0x7f || c == '\\' || c == '?' || c == '#') return false;
    }
    return true;
}

Parsed parse(const std::string& json, const std::string& repository, const std::vector<std::string>& wanted,
             const std::vector<std::string>& optional) {
    const Doc d(json);
    if (!d.ok() || d.toks[0].type != JT_OBJECT) return Refused(Refusal::bad_answer, "release");
    std::string tag;
    const int array = d.find(0, "assets");
    if (!d.string(0, "tag_name", &tag) || array < 0 || d.toks[array].type != JT_ARRAY) return Refused(Refusal::bad_answer, "tag_name");
    Version version;
    if (!version_parse(tag, &version)) return Refused(Refusal::bad_tag, tag);
    std::vector<Asset> found;
    std::vector<std::string> dropped;
    const std::string prefix = "https://github.com/" + repository + "/releases/download/";
    for (int i = array + 1; i < d.toks[array].next; i = d.toks[i].next) {
        if (d.toks[i].type != JT_OBJECT) continue;
        std::string name;
        const bool named = d.string(i, "name", &name);
        const bool needed = named && Contains(wanted, name);
        if (!needed && (!named || !Contains(optional, name))) continue;
        const Refusal broken = Take(d, i, name, prefix, &found);
        if (broken != Refusal::none && needed) return Refused(broken, name);
        if (broken != Refusal::none) {
            dropped.push_back(name);
            found.erase(std::remove_if(found.begin(), found.end(), [&](const Asset& a) { return a.name == name; }), found.end());
        }
    }
    // (a name that was twice, once good and once not: neither)
    for (const std::string& name : dropped)
        found.erase(std::remove_if(found.begin(), found.end(), [&](const Asset& a) { return a.name == name; }), found.end());
    Parsed p;
    p.release.tag = tag;
    p.release.version = version;
    p.release.assets = found;
    return p;
}

Parsed require(const Release& release, const std::vector<std::string>& names) {
    for (const std::string& n : names)
        if (!release.has(n)) return Refused(Refusal::missing, n);
    Parsed p;
    p.release = release;
    return p;
}

std::string api_url(const std::string& repository) { return "https://api.github.com/repos/" + repository + "/releases/latest"; }

std::string release_file_url(const std::string& repository, const std::string& release_file) {
    return "https://github.com/" + repository + "/releases/latest/download/" + release_file;
}

const char* failure_name(Failure f) {
    switch (f) {
        case Failure::none: return "none";
        case Failure::network: return "network";
        case Failure::server: return "server";
        case Failure::untrusted_address: return "untrusted_address";
        case Failure::bad_size: return "bad_size";
        case Failure::bad_digest: return "bad_digest";
        case Failure::no_space: return "no_space";
        case Failure::cannot_write: return "cannot_write";
        case Failure::cancelled: return "cancelled";
    }
    return "?";
}

// ---- addresses ------------------------------------------------------------------------------------

namespace {

constexpr const char* kApiPrefix = "https://api.github.com/";
constexpr const char* kGithubPrefix = "https://github.com/";
constexpr const wchar_t* kAgent = L"Heavenfall-PC";
constexpr int kMaxRedirects = 5;
constexpr size_t kMaxBody = 2u << 20;  // a release's JSON is a few kilobytes

// The test release's base (MH4UHF_TEST_API), "" in a release build or when not set
std::string TestBase() {
#ifdef MH4UHF_TEST_HOOKS
    const char* v = std::getenv("MH4UHF_TEST_API");
    std::string base = v != nullptr ? v : "";
    while (!base.empty() && (base.back() == '/' || base.back() == ' ' || base.back() == '\n' || base.back() == '\r')) base.pop_back();
    if (!StartsWith(base, "http://") && !StartsWith(base, "https://")) return "";
    return base;
#else
    return "";
#endif
}

struct Url {
    bool ok = false;
    bool https = false;
    bool user = false;  // user info in it (refused)
    std::wstring host, path;  // path with its query
    INTERNET_PORT port = 0;
};
Url Crack(const std::string& url) {
    Url u;
    const std::wstring w = Wide(url);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof uc;  // (the parts as pointers into w: an address of any length)
    uc.dwSchemeLength = uc.dwHostNameLength = uc.dwUrlPathLength = uc.dwUserNameLength = uc.dwPasswordLength =
        uc.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (w.empty() || !WinHttpCrackUrl(w.c_str(), static_cast<DWORD>(w.size()), 0, &uc)) return u;
    u.ok = uc.nScheme == INTERNET_SCHEME_HTTPS || uc.nScheme == INTERNET_SCHEME_HTTP;
    u.https = uc.nScheme == INTERNET_SCHEME_HTTPS;
    u.user = uc.dwUserNameLength > 0 || uc.dwPasswordLength > 0;
    if (uc.lpszHostName) u.host.assign(uc.lpszHostName, uc.dwHostNameLength);
    for (wchar_t& c : u.host) c = static_cast<wchar_t>(towlower(c));
    if (uc.lpszUrlPath) u.path.assign(uc.lpszUrlPath, uc.dwUrlPathLength);
    if (uc.lpszExtraInfo) u.path.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    if (u.path.empty()) u.path = L"/";
    u.port = uc.nPort;
    return u;
}

// An address the program may fetch: https on the API host (`api`) or on a release-download host (Hosts.java)
bool Allowed(const Url& u, bool api) {
    if (!u.ok || !u.https || u.user || u.port != INTERNET_DEFAULT_HTTPS_PORT) return false;
    if (api) return u.host == L"api.github.com";
    return u.host == L"github.com" || u.host == L"objects.githubusercontent.com" ||
           u.host == L"release-assets.githubusercontent.com" || u.host == L"github-releases.githubusercontent.com";
}

bool SameHost(const Url& a, const Url& b) { return a.ok && b.ok && !a.user && a.https == b.https && a.host == b.host && a.port == b.port; }

// One GET (Http.java): the addresses checked, redirects by hand, a generic agent, no compression and no cache
struct Response {
    HINTERNET ses = nullptr, con = nullptr, req = nullptr;
    DWORD status = 0;
    Failure failure = Failure::none;
    std::string detail;
    Response() = default;
    Response(const Response&) = delete;
    Response& operator=(const Response&) = delete;
    ~Response() { Close(); }
    void Close() {
        if (req) WinHttpCloseHandle(req);
        if (con) WinHttpCloseHandle(con);
        if (ses) WinHttpCloseHandle(ses);
        req = con = ses = nullptr;
    }
    std::string Header(const wchar_t* name) const {
        DWORD size = 0;  // (its size first: a redirect's target can be long)
        if (!req) return "";
        WinHttpQueryHeaders(req, WINHTTP_QUERY_CUSTOM, name, WINHTTP_NO_OUTPUT_BUFFER, &size, WINHTTP_NO_HEADER_INDEX);
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || size == 0) return "";
        std::wstring buf(size / sizeof(wchar_t) + 1, L'\0');
        if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_CUSTOM, name, buf.data(), &size, WINHTTP_NO_HEADER_INDEX)) return "";
        buf.resize(size / sizeof(wchar_t));
        return Narrow(buf);
    }
    int64_t ContentLength() const {
        const std::string v = Header(L"Content-Length");
        if (v.empty()) return -1;
        char* end = nullptr;
        const long long n = std::strtoll(v.c_str(), &end, 10);
        return end != nullptr && *end == 0 && n >= 0 ? n : -1;
    }
    // Some bytes of the body: their count (0 at the end), -1 when the connection failed
    long Read(void* buf, DWORD size) {
        DWORD got = 0;
        if (!WinHttpReadData(req, buf, size, &got)) return -1;
        return static_cast<long>(got);
    }
};

void Get(Response* r, const std::string& github_url, bool api, int64_t range_from, const wchar_t* accept) {
    const Url first = Crack(github_url);
    if (!Allowed(first, api)) {
        r->failure = Failure::untrusted_address, r->detail = github_url;
        return;
    }
    const std::string base = TestBase();
    const bool test = !base.empty();
    const Url test_host = test ? Crack(base) : Url{};
    std::string fetched = fetch_url(github_url);
    Url url = Crack(fetched);
    if (!(test ? SameHost(url, test_host) : Allowed(url, api))) {
        r->failure = Failure::untrusted_address, r->detail = fetched;
        return;
    }
    r->ses = WinHttpOpen(kAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!r->ses) r->ses = WinHttpOpen(kAgent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!r->ses) {
        r->failure = Failure::network, r->detail = "WinHttpOpen " + std::to_string(GetLastError());
        return;
    }
    WinHttpSetTimeouts(r->ses, kResolveTimeoutMs, kConnectTimeoutMs, kSendTimeoutMs, kReceiveTimeoutMs);
    for (int redirects = 0;; redirects++) {
        if (r->req) WinHttpCloseHandle(r->req), r->req = nullptr;
        if (r->con) WinHttpCloseHandle(r->con), r->con = nullptr;
        r->con = WinHttpConnect(r->ses, url.host.c_str(), url.port, 0);
        r->req = r->con ? WinHttpOpenRequest(r->con, L"GET", url.path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                             WINHTTP_DEFAULT_ACCEPT_TYPES, url.https ? WINHTTP_FLAG_SECURE : 0)
                        : nullptr;
        if (!r->req) {
            r->failure = Failure::network, r->detail = "WinHttpOpenRequest " + std::to_string(GetLastError());
            return;
        }
        DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(r->req, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof never);
        DWORD no_cache = WINHTTP_DISABLE_COOKIES;
        WinHttpSetOption(r->req, WINHTTP_OPTION_DISABLE_FEATURE, &no_cache, sizeof no_cache);
        std::wstring headers = L"Accept-Encoding: identity\r\nCache-Control: no-cache\r\n";
        if (accept != nullptr) headers += std::wstring(L"Accept: ") + accept + L"\r\n";
        if (range_from > 0) headers += L"Range: bytes=" + std::to_wstring(range_from) + L"-\r\n";
        if (!WinHttpSendRequest(r->req, headers.c_str(), static_cast<DWORD>(-1L), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(r->req, nullptr)) {
            r->failure = Failure::network, r->detail = Narrow(url.host) + ": WinHTTP error " + std::to_string(GetLastError());
            return;
        }
        DWORD code = 0, size = sizeof code;
        WinHttpQueryHeaders(r->req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code,
                            &size, WINHTTP_NO_HEADER_INDEX);
        if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
            std::string location = r->Header(L"Location");
            if (location.empty()) {
                r->failure = Failure::untrusted_address, r->detail = "a redirect without a target";
                return;
            }
            if (redirects >= kMaxRedirects) {
                r->failure = Failure::untrusted_address, r->detail = "too many redirects";
                return;
            }
            if (StartsWith(location, "/"))  // (a target on the same host)
                location = std::string(url.https ? "https://" : "http://") + Narrow(url.host) +
                           (url.port != (url.https ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT)
                                ? ":" + std::to_string(url.port)
                                : "") +
                           location;
            const Url next = Crack(location);
            if (!(test ? SameHost(next, test_host) : Allowed(next, api))) {
                r->failure = Failure::untrusted_address, r->detail = Narrow(next.host);
                return;
            }
            url = next;
            continue;
        }
        r->status = code;
        return;
    }
}

// A text answer (a release's JSON), at most kMaxBody bytes
Failure FetchText(const std::string& github_url, bool api, const wchar_t* accept, std::string* out, std::string* detail,
                  const std::atomic<bool>* cancel) {
    Response r;
    Get(&r, github_url, api, 0, accept);
    if (r.failure != Failure::none) {
        *detail = r.detail;
        return r.failure;
    }
    if (r.status < 200 || r.status >= 300) {
        *detail = std::to_string(r.status);
        return Failure::server;
    }
    out->clear();
    char buf[16384];
    for (;;) {
        if (Cancelled(cancel)) return Failure::cancelled;
        const long n = r.Read(buf, sizeof buf);
        if (n < 0) {
            *detail = "cut";
            return Failure::network;
        }
        if (n == 0) break;
        out->append(buf, static_cast<size_t>(n));
        if (out->size() > kMaxBody) {
            *detail = "too big";
            return Failure::server;
        }
    }
    return Failure::none;
}

// ---- SHA-256 (CNG)
struct Sha256 {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool ok = false;
    Sha256() {
        ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
             BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0;
    }
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;
    ~Sha256() {
        if (hash) BCryptDestroyHash(hash);
        if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    }
    void Update(const void* data, size_t n) {
        const unsigned char* p = static_cast<const unsigned char*>(data);
        while (ok && n > 0) {
            const ULONG part = static_cast<ULONG>(std::min<size_t>(n, 1u << 30));
            ok = BCryptHashData(hash, const_cast<unsigned char*>(p), part, 0) == 0;
            p += part, n -= part;
        }
    }
    std::string Hex() {
        unsigned char digest[32];
        if (!ok || BCryptFinishHash(hash, digest, sizeof digest, 0) != 0) return "";
        char hex[65];
        for (int i = 0; i < 32; i++) std::snprintf(hex + i * 2, 3, "%02x", digest[i]);
        return std::string(hex, 64);
    }
};

// The first `bytes` of a file into a hash; false when it can't be read
bool HashInto(const std::wstring& path, Sha256* h, int64_t bytes, const std::atomic<bool>* cancel) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (f == nullptr) return false;
    std::vector<char> buf(1 << 16);
    int64_t left = bytes;
    bool ok = true;
    while (ok && left > 0) {
        if (Cancelled(cancel)) {
            ok = false;
            break;
        }
        const size_t want = static_cast<size_t>(std::min<int64_t>(left, static_cast<int64_t>(buf.size())));
        const size_t n = std::fread(buf.data(), 1, want, f);
        if (n == 0) {
            ok = left <= 0;
            break;
        }
        h->Update(buf.data(), n);
        left -= static_cast<int64_t>(n);
    }
    std::fclose(f);
    return ok && left <= 0;
}

int64_t FileSize(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return -1;
    return (static_cast<int64_t>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
}

void DeleteQuietly(const std::wstring& path) { DeleteFileW(path.c_str()); }

int64_t FreeBytes(const std::wstring& dir) {
    ULARGE_INTEGER avail{};
    if (!GetDiskFreeSpaceExW(dir.c_str(), &avail, nullptr, nullptr)) return -1;
    return static_cast<int64_t>(avail.QuadPart);
}

enum class Step { done, restart, failed };
struct StepResult {
    Step step = Step::failed;
    Failure failure = Failure::none;
    std::string detail;
};
StepResult StepFail(Failure f, const std::string& detail) { return StepResult{Step::failed, f, detail}; }

// One request: the part gone on with from `have` (or made again), its bytes hashed and checked as they come
StepResult Fetch(const Asset& a, const std::wstring& part, int64_t have, const Progress& progress, const std::atomic<bool>* cancel) {
    Response r;
    Get(&r, a.url, false, have, L"application/octet-stream");
    if (r.failure != Failure::none) return StepFail(r.failure, r.detail);
    if (have > 0 && r.status == 416) return StepResult{Step::restart, Failure::none, "range"};
    if (r.status < 200 || r.status >= 300) return StepFail(Failure::server, std::to_string(r.status));
    bool append = false;
    if (r.status == 206) {
        const std::string range = r.Header(L"Content-Range");
        long long from = -1, to = -1, total = -1;
        if (std::sscanf(range.c_str(), "bytes %lld-%lld/%lld", &from, &to, &total) != 3 || from != have)
            return StepResult{Step::restart, Failure::none, "range"};
        if (total != a.size) {
            DeleteQuietly(part);
            return StepFail(Failure::bad_size, a.name);
        }
        append = true;
    } else {
        const int64_t length = r.ContentLength();
        if (length >= 0 && length != a.size) {
            DeleteQuietly(part);
            return StepFail(Failure::bad_size, a.name);
        }
        have = 0;
    }
    Sha256 h;
    if (append && !HashInto(part, &h, have, cancel))
        return Cancelled(cancel) ? StepFail(Failure::cancelled, a.name) : StepResult{Step::restart, Failure::none, "part"};
    FILE* out = _wfopen(part.c_str(), append ? L"ab" : L"wb");
    if (out == nullptr) return StepFail(Failure::cannot_write, a.name);
    std::vector<char> buf(1 << 16);
    int64_t total = have;
    StepResult result{Step::done, Failure::none, ""};
    for (;;) {
        if (Cancelled(cancel)) {
            result = StepFail(Failure::cancelled, a.name);
            break;
        }
        const long n = r.Read(buf.data(), static_cast<DWORD>(buf.size()));
        if (n < 0) {
            result = StepFail(Failure::network, a.name + " (cut at " + std::to_string(total) + " bytes)");
            break;
        }
        if (n == 0) break;
        total += n;
        if (total > a.size) {
            std::fclose(out), out = nullptr;
            DeleteQuietly(part);
            return StepFail(Failure::bad_size, a.name);
        }
        if (std::fwrite(buf.data(), 1, static_cast<size_t>(n), out) != static_cast<size_t>(n)) {
            const bool full = errno == ENOSPC;
            std::fclose(out), out = nullptr;
            return StepFail(full ? Failure::no_space : Failure::cannot_write, a.name);
        }
        h.Update(buf.data(), static_cast<size_t>(n));
        if (progress) progress(total, a.size);
    }
    if (out != nullptr) {
        const bool flushed = std::fflush(out) == 0 && FlushFileBuffers(reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(out))));
        const bool closed = std::fclose(out) == 0;
        if ((!flushed || !closed) && result.step == Step::done) return StepFail(Failure::cannot_write, a.name);
    }
    if (result.step != Step::done) return result;  // (the part stays: the next try goes on from it)
    if (total < a.size) return StepFail(Failure::network, "ended early: " + a.name);
    if (h.Hex() != a.sha256) {
        DeleteQuietly(part);
        return StepFail(Failure::bad_digest, a.name);
    }
    return result;
}

bool Finish(const std::wstring& part, const std::wstring& target) {
    return MoveFileExW(part.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

// Whether a failed try is worth another: the network, a server's passing error, a file that came wrong
bool WorthAnother(const StepResult& r) {
    if (r.step == Step::restart) return true;
    switch (r.failure) {
        case Failure::network:
        case Failure::bad_size:
        case Failure::bad_digest: return true;
        case Failure::server: {
            const int status = std::atoi(r.detail.c_str());
            return status >= 500 || status == 408 || status == 429;
        }
        default: return false;
    }
}

// Waits `ms` unless cancelled; false when cancelled
bool Pause(int ms, const std::atomic<bool>* cancel) {
    for (int waited = 0; waited < ms; waited += 50) {
        if (Cancelled(cancel)) return false;
        Sleep(50);
    }
    return !Cancelled(cancel);
}

}  // namespace

std::string fetch_url(const std::string& github_url) {
    const std::string base = TestBase();
    if (base.empty()) return github_url;
    if (StartsWith(github_url, kApiPrefix)) return base + "/api/" + github_url.substr(std::strlen(kApiPrefix));
    if (StartsWith(github_url, kGithubPrefix)) return base + "/github/" + github_url.substr(std::strlen(kGithubPrefix));
    return github_url;
}

bool test_hooks() {
#ifdef MH4UHF_TEST_HOOKS
    return true;
#else
    return false;
#endif
}

// ---- the client -----------------------------------------------------------------------------------

Answer latest(const std::string& repository, const std::string& release_file, const std::vector<std::string>& wanted,
              const std::vector<std::string>& optional, const std::atomic<bool>* cancel) {
    Answer a;
    std::string text, detail;
    if (FetchText(api_url(repository), true, L"application/vnd.github+json", &text, &detail, cancel) == Failure::none) {
        Parsed p = parse(text, repository, wanted, optional);
        if (p.ok()) {
            a.ok = true, a.release = p.release;
            return a;
        }
    }
    // (no usable answer from the API: the release file next)
    a.via_release_file = true;
    if (Cancelled(cancel)) {
        a.failure = Failure::cancelled;
        return a;
    }
    const Failure f = FetchText(release_file_url(repository, release_file), false, L"application/json", &text, &detail, cancel);
    if (f != Failure::none) {
        a.failure = f, a.detail = detail;
        return a;
    }
    Parsed p = parse(text, repository, wanted, optional);
    if (!p.ok()) {
        a.refusal = p.refusal, a.detail = p.detail;
        return a;
    }
    a.ok = true, a.release = p.release;
    return a;
}

// ---- the download ---------------------------------------------------------------------------------

std::string part_of(const std::string& dir, const std::string& name) { return dir + "/" + name + ".part"; }

Download download(const Asset& asset, const std::string& dir, const Progress& progress, const std::atomic<bool>* cancel) {
    Download d;
    if (!file_name_ok(asset.name)) {
        d.failure = Failure::untrusted_address, d.detail = asset.name;
        return d;
    }
    std::error_code ec;
    fs::create_directories(PathOf(dir), ec);
    if (!fs::is_directory(PathOf(dir), ec)) {
        d.failure = Failure::cannot_write, d.detail = dir;
        return d;
    }
    const std::wstring target = Wide(dir + "/" + asset.name), part = Wide(part_of(dir, asset.name));
    d.path = dir + "/" + asset.name;
    const auto good = [&](const std::wstring& file) {
        Sha256 h;
        return FileSize(file) == asset.size && HashInto(file, &h, asset.size, cancel) && h.Hex() == asset.sha256;
    };
    if (FileSize(target) >= 0) {
        if (good(target)) {
            if (progress) progress(asset.size, asset.size);
            return d;
        }
        DeleteQuietly(target);
    }
    StepResult last;
    for (int attempt = 0; attempt < kDownloadTries; attempt++) {
        if (Cancelled(cancel)) {
            d.failure = Failure::cancelled, d.detail = asset.name;
            return d;
        }
        int64_t have = std::max<int64_t>(FileSize(part), 0);
        if (have > asset.size) DeleteQuietly(part), have = 0;
        if (have == asset.size) {
            if (good(part) && Finish(part, target)) {
                if (progress) progress(asset.size, asset.size);
                return d;
            }
            DeleteQuietly(part), have = 0;
        }
        const int64_t free = FreeBytes(Wide(dir));
        if (free >= 0 && free < asset.size - have + kReserveBytes) {
            d.failure = Failure::no_space, d.detail = asset.name;
            return d;
        }
        d.tries++;
        last = Fetch(asset, part, have, progress, cancel);
        if (last.step == Step::done) {
            if (!Finish(part, target)) {
                d.failure = Failure::cannot_write, d.detail = asset.name;
                return d;
            }
            return d;
        }
        if (last.step == Step::restart) DeleteQuietly(part);  // (the range was not honoured: once again from zero)
        std::fprintf(stderr, "[heavenfall] %s: try %d of %d: %s %s\n", asset.name.c_str(), attempt + 1, kDownloadTries,
                     last.step == Step::restart ? "restart" : failure_name(last.failure), last.detail.c_str());
        if (!WorthAnother(last) || attempt + 1 >= kDownloadTries) break;
        if (!Pause(500 << attempt, cancel)) {
            d.failure = Failure::cancelled, d.detail = asset.name;
            return d;
        }
    }
    d.failure = last.step == Step::restart ? Failure::server : last.failure;
    d.detail = last.step == Step::restart ? "range" : last.detail;
    return d;
}

bool sha256_file(const std::string& path, std::string* hex) {
    const std::wstring w = Wide(path);
    const int64_t size = FileSize(w);
    if (size < 0) return false;
    Sha256 h;
    if (!HashInto(w, &h, size, nullptr)) return false;
    *hex = h.Hex();
    return !hex->empty();
}

}  // namespace pcrel
