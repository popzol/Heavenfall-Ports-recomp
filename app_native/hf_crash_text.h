// Heavenfall (1.1.2): the text of the app's own part of the report at a stop (hf_crash_report.cpp), apart so that a host
// test reads it (app_native/tests/hf_crash_text_test.cpp): an options file's values a few to a line, names, passwords
// and keys hidden and IPv4 addresses masked as the log's [settings] lines have them (diag.cpp diag_secret_key and
// diag_mask), and the numbers of /proc's "Name:   1234 kB" lines. Async-signal-safe: fixed buffers, no allocation, no
// library calls; the caller reads the files and writes the lines.
#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace hfcrash {

// A bounded text: what does not fit is dropped, never written past the end.
class Text {
public:
    Text(char* out, std::size_t capacity) : out_(out), capacity_(capacity) {}
    void Put(char c) {
        if (size_ < capacity_) out_[size_++] = c;
    }
    void Str(const char* s) {
        while (*s != '\0') Put(*s++);
    }
    void Mem(const char* s, std::size_t n) {
        for (std::size_t i = 0; i < n; ++i) Put(s[i]);
    }
    void Dec(long long value) {
        if (value < 0) {
            Put('-');
            value = -value;
        }
        char digits[20];
        int n = 0;
        do {
            digits[n++] = static_cast<char>('0' + value % 10);
            value /= 10;
        } while (value != 0);
        while (n > 0) Put(digits[--n]);
    }
    void Hex(std::uint64_t value, int digits) {
        Str("0x");
        for (int shift = 4 * (digits - 1); shift >= 0; shift -= 4) Put("0123456789abcdef"[(value >> shift) & 0xF]);
    }
    const char* data() const { return out_; }
    std::size_t size() const { return size_; }
    void Clear() { size_ = 0; }

private:
    char* out_;
    std::size_t capacity_;
    std::size_t size_ = 0;
};

inline char Lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

// Whether `word` (lower case) is in s[0, n), ignoring case.
inline bool Contains(const char* s, std::size_t n, const char* word) {
    std::size_t w = 0;
    while (word[w] != '\0') ++w;
    for (std::size_t i = 0; i + w <= n; ++i) {
        std::size_t k = 0;
        while (k < w && Lower(s[i + k]) == word[k]) ++k;
        if (k == w) return true;
    }
    return false;
}

// diag_secret_key's rule: a key with a name, a password or a key in it is shown only as set or not, one with "lobby" or
// "address" in it is shown masked instead.
inline bool HiddenKey(const char* key, std::size_t n) {
    if (Contains(key, n, "lobby") || Contains(key, n, "address")) return false;
    for (const char* word : {"password", "passphrase", "secret", "token", "nickname", "name", "key"}) {
        if (Contains(key, n, word)) return true;
    }
    return false;
}

inline bool Digit(char c) {
    return c >= '0' && c <= '9';
}

// diag_mask's rule: an IPv4 address's last two numbers as x ("192.168.x.x"); control characters as '?'.
inline void PutMasked(Text& t, const char* s, std::size_t n) {
    for (std::size_t p = 0; p < n;) {
        if (Digit(s[p]) && (p == 0 || (!Digit(s[p - 1]) && s[p - 1] != '.'))) {
            std::size_t q = p, third = 0;
            int parts = 0;
            bool shaped = false;
            for (;;) {
                std::size_t digits = 0;
                while (q < n && Digit(s[q]) && digits < 4) ++q, ++digits;
                if (digits == 0 || digits > 3) break;
                if (++parts == 4) {
                    shaped = !(q < n && (Digit(s[q]) || s[q] == '.'));
                    break;
                }
                if (q >= n || s[q] != '.') break;
                ++q;
                if (parts == 2) third = q;
            }
            if (shaped && third != 0) {
                t.Mem(s + p, third - p);
                t.Str("x.x");
                p = q;
                continue;
            }
        }
        const unsigned char c = static_cast<unsigned char>(s[p]);
        t.Put(c < 0x20 || c == 0x7f ? '?' : s[p]);
        ++p;
    }
}

// An options file's text, given in pieces (Feed, then Finish), as lines "    <title>: Section.Key=value, ..." of about
// 200 characters, each to emit(text, n) with its newline: comments and blank lines left out, a hidden key's value as
// "(set)" or "(none)", a value cut at 96 characters. A file with no values gives "    <title>: none".
class IniLines {
public:
    using Emit = void (*)(const char* text, std::size_t n);
    IniLines(const char* title, Emit emit) : title_(title), emit_(emit), out_(out_buffer_, sizeof out_buffer_) {}

    void Feed(const char* data, std::size_t n) {
        for (std::size_t i = 0; i < n; ++i) {
            if (data[i] == '\n') {
                Line(line_, line_n_);
                line_n_ = 0;
            } else if (line_n_ < sizeof line_) {
                line_[line_n_++] = data[i];
            }
        }
    }
    void Finish() {
        if (line_n_ != 0) Line(line_, line_n_);
        line_n_ = 0;
        if (items_ == 0 && !any_) {
            out_.Clear();
            Start();
            out_.Str(" none");
            items_ = 1;
        }
        Flush();
    }

private:
    static bool Blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }

    void Start() {
        out_.Str("    ");
        out_.Str(title_);
        out_.Str(":");
    }
    void Flush() {
        if (items_ == 0) return;
        out_.Put('\n');
        emit_(out_.data(), out_.size());
        out_.Clear();
        items_ = 0;
    }
    void Line(const char* s, std::size_t n) {
        std::size_t a = 0;
        while (a < n && Blank(s[a])) ++a;
        while (n > a && Blank(s[n - 1])) --n;
        if (a == n || s[a] == '#' || s[a] == ';') return;
        if (s[a] == '[' && s[n - 1] == ']') {
            section_n_ = 0;
            for (std::size_t i = a + 1; i + 1 < n && section_n_ < sizeof section_; ++i) section_[section_n_++] = s[i];
            return;
        }
        std::size_t eq = a;
        while (eq < n && s[eq] != '=') ++eq;
        if (eq == n) return;
        std::size_t key_end = eq;
        while (key_end > a && Blank(s[key_end - 1])) --key_end;
        std::size_t value = eq + 1;
        while (value < n && Blank(s[value])) ++value;
        Item(s + a, key_end - a, s + value, n - value);
    }
    void Item(const char* key, std::size_t key_n, const char* value, std::size_t value_n) {
        char item[256];
        Text t(item, sizeof item);
        if (section_n_ != 0) {
            PutMasked(t, section_, section_n_);
            t.Put('.');
        }
        PutMasked(t, key, key_n);
        t.Put('=');
        if (HiddenKey(key, key_n)) {
            t.Str(value_n != 0 ? "(set)" : "(none)");
        } else {
            PutMasked(t, value, value_n < 96 ? value_n : 96);
            if (value_n > 96) t.Str("...");
        }
        any_ = true;
        if (items_ != 0 && out_.size() + 2 + t.size() > 200) Flush();
        if (items_ == 0) Start();
        out_.Str(items_ != 0 ? ", " : " ");
        out_.Mem(item, t.size());
        ++items_;
    }

    const char* title_;
    Emit emit_;
    char out_buffer_[512];
    Text out_;
    char line_[512];
    std::size_t line_n_ = 0;
    char section_[64];
    std::size_t section_n_ = 0;
    int items_ = 0;
    bool any_ = false;
};

// The number after `name` at the start of one of the lines of s[0, n) ("VmRSS:\t  81234 kB": 81234); -1 when none.
inline long long ProcNumber(const char* s, std::size_t n, const char* name) {
    std::size_t w = 0;
    while (name[w] != '\0') ++w;
    for (std::size_t i = 0; i + w <= n; ++i) {
        if (i != 0 && s[i - 1] != '\n') continue;
        std::size_t k = 0;
        while (k < w && s[i + k] == name[k]) ++k;
        if (k != w) continue;
        std::size_t p = i + w;
        while (p < n && (s[p] == ' ' || s[p] == '\t')) ++p;
        if (p >= n || !Digit(s[p])) return -1;
        long long v = 0;
        while (p < n && Digit(s[p])) v = v * 10 + (s[p++] - '0');
        return v;
    }
    return -1;
}

}  // namespace hfcrash
