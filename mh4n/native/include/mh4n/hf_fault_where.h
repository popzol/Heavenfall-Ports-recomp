// Heavenfall (B370): where a bad guest access happened, in the game's terms, for the fault report (fault.cpp).
//
// The recompiled code keeps the guest's registers in its own variables and stores them only at calls and returns, so
// the report's LR can be many calls old. The native pc of the fault, the native return addresses up the host's frame
// chain and the code library's table of functions (each guest function's native code, RCodeInfo.table) name the guest
// function that faulted and the guest functions it was called from; a pc outside the library is the app's own code (a
// hook, the runtime). Everything here is async-signal-safe: fixed buffers, no allocation, a caller-given safe read.
// (1.1.2) Also the text of the report's further lines: the native registers, the memory around the access and the
// guest threads (fault.cpp, the scheduler's part of the report).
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
    // (the crash report's additions: decimal, two hex digits without 0x, one character)
    void Dec(std::uint64_t value) {
        char digits[20];
        int n = 0;
        do {
            digits[n++] = static_cast<char>('0' + value % 10);
            value /= 10;
        } while (value != 0);
        while (n > 0) Put(digits[--n]);
    }
    void Byte(std::uint8_t value) {
        Put("0123456789abcdef"[value >> 4]);
        Put("0123456789abcdef"[value & 0xF]);
    }
    void Put(char c) {
        if (size_ < capacity_) out_[size_] = c;
        ++size_;
    }
    std::size_t size() const { return size_ < capacity_ ? size_ : capacity_; }

private:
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

// (1.1.2) One line: the native registers where the thread stopped, `n` of them under `names`, then sp and pc. The
// recompiled code keeps the guest's registers in these while it runs, so they hold what the stored ones may not yet.
inline std::size_t FormatNativeRegisters(char* out, std::size_t capacity, const char* const* names,
                                         const std::uintptr_t* values, int n, std::uintptr_t sp, std::uintptr_t pc) {
    Text t(out, capacity);
    t.Str("mh4n: the native registers at the stop:");
    for (int i = 0; i < n; ++i) {
        t.Str(" ");
        t.Str(names[i]);
        t.Str(" ");
        t.Hex(values[i], 16);
    }
    t.Str(" sp ");
    t.Hex(sp, 16);
    t.Str(" pc ");
    t.Hex(pc, 16);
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

// ---- the crash report's additions (1.1.2): the memory around the access and the guest threads -------------------
// Written only at the stop, from what is already there: nothing is kept for them while the game runs.

inline constexpr std::size_t kLineBytes = 16;

// One line of a memory dump: its address (`label`, `digits` hex digits), its 16 bytes in hex and as text (printable
// ASCII, '.' for the rest), or `why_not` in their place when `bytes` is nullptr; '>' starts the line of the access.
//   "> 0x08001230: 00 11 22 33 44 55 66 77-88 99 aa bb cc dd ee ff  |..\"3DUfw........|"
//   "  0x08001270: (not readable)"
inline std::size_t FormatMemoryLine(char* out, std::size_t capacity, std::uint64_t label, int digits,
                                    const std::uint8_t* bytes, const char* why_not, bool mark) {
    Text t(out, capacity);
    t.Str(mark ? "> " : "  ");
    t.Hex(label, digits);
    t.Str(": ");
    if (bytes == nullptr) {
        t.Str(why_not);
    } else {
        for (std::size_t i = 0; i < kLineBytes; ++i) {
            if (i != 0) t.Put(i == 8 ? '-' : ' ');
            t.Byte(bytes[i]);
        }
        t.Str("  |");
        for (std::size_t i = 0; i < kLineBytes; ++i) {
            t.Put(bytes[i] >= 0x20 && bytes[i] < 0x7f ? static_cast<char>(bytes[i]) : '.');
        }
        t.Put('|');
    }
    t.Put('\n');
    return t.size();
}

// The memory around `at`: whole lines of 16 bytes from `before` bytes below the line that holds `at` to `after` bytes
// past it (both rounded up to whole lines). Only lines inside [lo, hi) are read, with `read(address, out16)` (a safe
// read: false when the line can't be read, "(not readable)"); the others say `outside`. A line's label is its address
// less `label_base` (the guest's own address with the reservation's base; 0: the host's), in `digits` hex digits.
// `emit(text, n)` gets each line.
template <class Read, class Emit>
void DumpAround(std::uintptr_t at, std::uintptr_t lo, std::uintptr_t hi, std::uintptr_t label_base, int digits,
                std::size_t before, std::size_t after, const char* outside, Read read, Emit emit) {
    const std::uintptr_t line = at & ~static_cast<std::uintptr_t>(kLineBytes - 1);
    const std::uintptr_t down = (before + kLineBytes - 1) & ~(kLineBytes - 1);
    const std::uintptr_t up = (after + kLineBytes - 1) & ~(kLineBytes - 1);
    const std::uintptr_t first = line >= down ? line - down : 0;
    const std::uintptr_t most = ~static_cast<std::uintptr_t>(0) - (kLineBytes - 1);  // the last line's start
    const std::uintptr_t last = line <= most - up ? line + up : most;
    for (std::uintptr_t address = first;; address += kLineBytes) {
        std::uint8_t bytes[kLineBytes];
        const bool inside = address >= lo && address < hi && hi - address >= kLineBytes;
        const bool readable = inside && read(address, bytes);
        char text[96];
        const std::uint64_t label = static_cast<std::uint64_t>(address - label_base) &
                                    (digits >= 16 ? ~std::uint64_t{0} : (std::uint64_t{1} << (4 * digits)) - 1);
        emit(text, FormatMemoryLine(text, sizeof text, label, digits, readable ? bytes : nullptr,
                                    inside ? "(not readable)" : outside, address == line));
        if (address >= last) break;
    }
}

// What the report says of one guest thread the scheduler knows, its registers as the thread last stored them (the
// recompiled code stores them at calls and returns; a thread that isn't running stored them when it was switched out).
struct ThreadFacts {
    std::uint32_t id = 0;
    const char* name = "";           // the kernel's name of it
    const char* state = "";          // "Running", "Ready", "WaitSynchAny"...
    std::uint32_t priority = 0;
    std::int32_t processor = 0;      // its processor id (0 the application core, 1 the system core)
    bool has_registers = false;      // false: no fiber (and so no registers) yet
    std::uint32_t pc = 0, lr = 0, sp = 0;
    std::uint32_t wait_address = 0;  // waits on an address arbiter at this address (0: not such a wait)
    bool current = false;            // the thread its core runs now
};

// "  thread 5 "mh4u-0x00100abc": WaitArb at 0x08123450, priority 48, processor 1, pc 0x00123456 lr 0x00bfa874
// sp 0x0ffffe80" and ", its core's current" for a thread a core runs now. A name's control characters show as '?',
// and a name is cut at 48 characters.
inline std::size_t FormatThread(char* out, std::size_t capacity, const ThreadFacts& f) {
    Text t(out, capacity);
    t.Str("  thread ");
    t.Dec(f.id);
    t.Str(" \"");
    const char* name = f.name != nullptr ? f.name : "";
    for (int i = 0; name[i] != '\0' && i < 48; ++i) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        t.Put(c < 0x20 || c == 0x7f ? '?' : static_cast<char>(c));
    }
    t.Str("\": ");
    t.Str(f.state);
    if (f.wait_address != 0) {
        t.Str(" at ");
        t.Hex(f.wait_address, 8);
    }
    t.Str(", priority ");
    t.Dec(f.priority);
    t.Str(", processor ");
    if (f.processor < 0) {
        t.Put('-');
        t.Dec(static_cast<std::uint64_t>(-static_cast<std::int64_t>(f.processor)));
    } else {
        t.Dec(static_cast<std::uint64_t>(f.processor));
    }
    if (f.has_registers) {
        t.Str(", pc ");
        t.Hex(f.pc, 8);
        t.Str(" lr ");
        t.Hex(f.lr, 8);
        t.Str(" sp ");
        t.Hex(f.sp, 8);
    } else {
        t.Str(", no registers yet");
    }
    if (f.current) t.Str(", its core's current");
    t.Put('\n');
    return t.size();
}

}  // namespace mh4n::fault_where
