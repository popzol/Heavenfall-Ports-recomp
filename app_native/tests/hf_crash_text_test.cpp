// Host tests of hf_crash_text.h (1.1.2: the app's own part of the report at a stop): the options in use with names,
// passwords and keys hidden and addresses masked as the log's [settings] lines have them, and /proc's numbers. Plain
// C++17, no framework. Build and run: app_native/tests/run_tests.sh
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "../hf_crash_text.h"

static int failures = 0;
#define CHECK(cond)                                                         \
    do {                                                                    \
        if (!(cond)) {                                                      \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            ++failures;                                                     \
        }                                                                   \
    } while (0)

static std::string g_out;
static void capture(const char* text, std::size_t n) { g_out.append(text, n); }

// The file's text fed in pieces of `piece` bytes (a read's chunk ends anywhere, inside a line too).
static std::string lines_of(const char* title, const std::string& file, std::size_t piece) {
    g_out.clear();
    hfcrash::IniLines lines(title, capture);
    for (std::size_t at = 0; at < file.size(); at += piece) lines.Feed(file.data() + at, std::min(piece, file.size() - at));
    lines.Finish();
    return g_out;
}

static std::string masked(const char* s) {
    char out[128];
    hfcrash::Text t(out, sizeof out);
    hfcrash::PutMasked(t, s, std::strlen(s));
    return std::string(out, t.size());
}

static bool hidden(const char* key) { return hfcrash::HiddenKey(key, std::strlen(key)); }

// The log's [settings] rule (diag_secret_key): a name, a password or a key is hidden; a lobby or an address is masked
static void hidden_keys() {
    CHECK(hidden("Password"));
    CHECK(hidden("RoomPassphrase"));
    CHECK(hidden("NickName"));
    CHECK(hidden("ApiToken"));
    CHECK(hidden("ChatKey"));
    CHECK(!hidden("LobbyName"));      // (a lobby: masked, not hidden)
    CHECK(!hidden("ServerAddress"));
    CHECK(!hidden("Volume"));
    CHECK(!hidden("RenderScale"));
}

static void addresses_masked() {
    CHECK(masked("192.168.1.20:5000") == "192.168.x.x:5000");
    CHECK(masked("host 10.0.0.1 and 8.8.8.8") == "host 10.0.x.x and 8.8.x.x");
    CHECK(masked("1.2.3.4.5") == "1.2.3.4.5");       // (not an address)
    CHECK(masked("v1.10.2") == "v1.10.2");
    CHECK(masked("1234.5.6.7") == "1234.5.6.7");
    CHECK(masked("a\tb") == "a?b");                  // (a control character)
}

static void options_in_lines() {
    const std::string file =
        "; the app's options\r\n"
        "[Audio]\r\n"
        "Volume = 80\r\n"
        "\r\n"
        "[Online]\n"
        "Nickname = Hunter\n"
        "LobbyAddress=192.168.1.20:5000\n"
        "Password =\n"
        "  # a comment\n"
        "Broken line without an equals sign\n"
        "Last = 1";  // (no newline at the end)
    const std::string want =
        "    t: Audio.Volume=80, Online.Nickname=(set), Online.LobbyAddress=192.168.x.x:5000, Online.Password=(none), "
        "Online.Last=1\n";
    for (std::size_t piece : {1u, 3u, 7u, 1024u}) CHECK(lines_of("t", file, piece) == want);
}

static void long_files_go_on_several_lines() {
    std::string file = "[Graphics]\n";
    for (int i = 0; i < 40; i++) file += "Key" + std::to_string(i) + "Value = " + std::to_string(i) + "\n";
    // (Key... names are hidden: "key" is in them)
    for (int i = 0; i < 40; i++) file += "Option" + std::to_string(i) + " = " + std::to_string(i * 3) + "\n";
    const std::string out = lines_of("mh4u.ini", file, 64);
    int lines = 0;
    std::size_t start = 0;
    for (std::size_t at = 0; at < out.size(); at++) {
        if (out[at] != '\n') continue;
        const std::string line = out.substr(start, at - start);
        CHECK(line.rfind("    mh4u.ini: ", 0) == 0);  // (each line with its title)
        CHECK(line.size() <= 200 + 64);
        start = at + 1;
        lines++;
    }
    CHECK(lines >= 5);
    CHECK(out.find("Graphics.Key0Value=(set)") != std::string::npos);
    CHECK(out.find("Graphics.Option39=117") != std::string::npos);
    CHECK(out.back() == '\n');
}

static void long_values_cut() {
    const std::string value(300, 'v');
    const std::string out = lines_of("t", "Long = " + value + "\n", 1024);
    CHECK(out == "    t: Long=" + std::string(96, 'v') + "...\n");
}

static void empty_file() {
    CHECK(lines_of("t", "", 16) == "    t: none\n");
    CHECK(lines_of("t", "; only a comment\n[Section]\n", 16) == "    t: none\n");
}

static void proc_numbers() {
    const std::string status = "Name:\tmain\nVmPeak:\t  999 kB\nVmRSS:\t  81234 kB\nVmHWM:   9 kB\nThreads:\t54\n";
    CHECK(hfcrash::ProcNumber(status.data(), status.size(), "VmRSS:") == 81234);
    CHECK(hfcrash::ProcNumber(status.data(), status.size(), "VmHWM:") == 9);
    CHECK(hfcrash::ProcNumber(status.data(), status.size(), "Threads:") == 54);
    CHECK(hfcrash::ProcNumber(status.data(), status.size(), "VmSwap:") == -1);  // (not there)
    CHECK(hfcrash::ProcNumber(status.data(), status.size(), "Name:") == -1);    // (not a number)
    CHECK(hfcrash::ProcNumber(status.data(), status.size(), "RSS:") == -1);     // (only at a line's start)
}

static void text_is_bounded() {
    char out[8 + 4];
    std::memset(out, '#', sizeof out);
    hfcrash::Text t(out, 8);
    t.Str("0123456789");
    t.Dec(-42);
    CHECK(t.size() == 8);
    CHECK(std::string(out, 8) == "01234567");
    CHECK(out[8] == '#');
    char num[32];
    hfcrash::Text n(num, sizeof num);
    n.Dec(-42);
    n.Put(' ');
    n.Hex(0x43, 4);
    CHECK(std::string(num, n.size()) == "-42 0x0043");
}

int main() {
    hidden_keys();
    addresses_masked();
    options_in_lines();
    long_files_go_on_several_lines();
    long_values_cut();
    empty_file();
    proc_numbers();
    text_is_bounded();
    std::printf("hf_crash_text_test: %d failure(s)\n", failures);
    return failures;
}
