// Heavenfall (B370): where a bad guest access happened, in the game's terms, for the fault report (fault.cpp).
//
// The recompiled code keeps the guest's registers in its own variables and stores them only at calls and returns, so
// the report's LR can be many calls old. The native pc of the fault, the native return addresses up the host's frame
// chain and the code library's table of functions (each guest function's native code, RCodeInfo.table) name the guest
// function that faulted and the guest functions it was called from; a pc outside the library is the app's own code (a
// hook, the runtime). Everything here is async-signal-safe: fixed buffers, no allocation, a caller-given safe read.
#pragma once

#include <cstddef>
#include <cstdint>

namespace mh4n::fault_where {

// One recompiled guest function: the first byte of its native code and its guest address (bit 0 set: Thumb).
struct Entry {
    std::uintptr_t host;
    std::uint32_t guest;
};

// The code library's functions sorted by native address, and the library's native range [lo, hi).
struct Map {
    const Entry* entries = nullptr;
    std::size_t count = 0;
    std::uintptr_t lo = 0;
    std::uintptr_t hi = 0;
};

// The guest function whose native code holds `pc`: the last one starting at or below it, inside the library's range;
// nullptr outside it (or with no library).
inline const Entry* Find(const Map& map, std::uintptr_t pc) {
    if (map.entries == nullptr || map.count == 0 || pc < map.lo || pc >= map.hi || pc < map.entries[0].host) {
        return nullptr;
    }
    std::size_t lo = 0, hi = map.count;  // the answer is in [lo, hi)
    while (hi - lo > 1) {
        const std::size_t mid = lo + (hi - lo) / 2;
        if (map.entries[mid].host <= pc) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return &map.entries[lo];
}

// A bounded text: what does not fit is counted, never written.
class Text {
public:
    Text(char* out, std::size_t capacity) : out_(out), capacity_(capacity) {}
    void Str(const char* s) {
        while (*s != '\0') Put(*s++);
    }
    void Hex(std::uint64_t value, int digits) {
        Str("0x");
        for (int shift = 4 * (digits - 1); shift >= 0; shift -= 4) Put("0123456789abcdef"[(value >> shift) & 0xF]);
    }
    void Offset(std::uint64_t value) {  // +0x<value> with no leading zeros
        Str("+0x");
        int shift = 60;
        while (shift > 0 && ((value >> shift) & 0xF) == 0) shift -= 4;
        for (; shift >= 0; shift -= 4) Put("0123456789abcdef"[(value >> shift) & 0xF]);
    }
    std::size_t size() const { return size_ < capacity_ ? size_ : capacity_; }

private:
    void Put(char c) {
        if (size_ < capacity_) out_[size_] = c;
        ++size_;
    }
    char* out_;
    std::size_t capacity_;
    std::size_t size_ = 0;
};

// A guest function and the native offset inside it: "0x00bfa83c +0x1a4", "0x0111e000 (thumb) +0x10".
inline void PutGuest(Text& t, const Entry& e, std::uintptr_t at) {
    t.Hex(e.guest & ~1u, 8);
    if ((e.guest & 1u) != 0) t.Str(" (thumb)");
    t.Str(" ");
    t.Offset(at - e.host);
}

// One line: where the fault was (the game's code, the app's own code, or no library known) and where it was called
// from, nearest first. Returns the length written (cut at `capacity`).
inline std::size_t FormatWhere(char* out, std::size_t capacity, const Map& map, std::uintptr_t pc,
                               const std::uintptr_t* returns, std::size_t n) {
    Text t(out, capacity);
    if (map.entries == nullptr || map.count == 0) {
        t.Str("mh4n: the game's code is not known here (no code library); native pc ");
        t.Hex(pc, 16);
        t.Str("\n");
        return t.size();
    }
    if (const Entry* e = Find(map, pc)) {
        t.Str("mh4n: in the game's code at ");
        PutGuest(t, *e, pc);
    } else {
        t.Str("mh4n: in the app's own code (native ");
        t.Hex(pc, 16);
        t.Str("), not the game's");
    }
    for (std::size_t i = 0; i < n; ++i) {
        t.Str(i == 0 ? "; called from " : ", ");
        if (const Entry* e = Find(map, returns[i])) {
            PutGuest(t, *e, returns[i]);
        } else {
            t.Str("the app's own code");
        }
    }
    t.Str("\n");
    return t.size();
}

// One line: the guest's 16 registers as the recompiled code last stored them.
inline std::size_t FormatRegisters(char* out, std::size_t capacity, const std::uint32_t* regs) {
    static const char* const kNames[16] = {"r0", "r1", "r2", "r3",  "r4",  "r5", "r6", "r7",
                                           "r8", "r9", "r10", "r11", "r12", "sp", "lr", "pc"};
    Text t(out, capacity);
    t.Str("mh4n: the guest's registers as last stored:");
    for (int i = 0; i < 16; ++i) {
        t.Str(" ");
        t.Str(kNames[i]);
        t.Str(" ");
        t.Hex(regs[i], 8);
    }
    t.Str("\n");
    return t.size();
}

// The native frame chain from `fp` (AArch64 and x86-64: a frame is [the caller's fp, the return address]): up to `max`
// return addresses into `out`, nearest first. `read(at, two)` reads the two 64-bit words at `at`, false when it cannot
// (a safe read: the handler's memory may be anything). The walk stops at the chain's end (0), at a frame that is not
// 8-aligned, below `sp`, more than 8 MiB above it or not above the last one, or that cannot be read.
template <class Read>
std::size_t WalkFrames(std::uintptr_t fp, std::uintptr_t sp, Read read, std::uintptr_t* out, std::size_t max) {
    constexpr std::uintptr_t kMostStack = std::uintptr_t{8} << 20;
    std::size_t n = 0;
    while (n < max && fp != 0 && fp % 8 == 0 && fp >= sp && fp - sp <= kMostStack) {
        std::uint64_t two[2];
        if (!read(fp, two)) break;
        out[n++] = static_cast<std::uintptr_t>(two[1]);
        const std::uintptr_t next = static_cast<std::uintptr_t>(two[0]);
        if (next <= fp) break;
        fp = next;
    }
    return n;
}

}  // namespace mh4n::fault_where
