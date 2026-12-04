// Heavenfall (B370): a bad guest access names where it happened in the game's terms (mh4n/hf_fault_where.h): the
// guest function whose native code faulted, the guest functions it was called from, or that the fault was in the
// app's own code; and the guest registers as last stored. Before, the report gave only the address and the last LR
// the recompiled code stored, which can be many calls old. (1.1.2) The report's further lines: the memory around the
// access, the guest threads and the native registers.
#include <doctest/doctest.h>

#include <cstdint>
#include <cstring>
#include <string>

#include "mh4n/hf_fault_where.h"

namespace fw = mh4n::fault_where;

namespace {

// Three guest functions laid out in a made-up library at native 0x1000-0x3000.
const fw::Entry kEntries[] = {{0x1000, 0x00bfa83c}, {0x1400, 0x00bfa6c0}, {0x2000, 0x0111e001}};
const fw::Map kMap{kEntries, 3, 0x1000, 0x3000};

std::string Where(const fw::Map& map, std::uintptr_t pc, const std::uintptr_t* returns, std::size_t n) {
    char out[512];
    const std::size_t size = fw::FormatWhere(out, sizeof out, map, pc, returns, n);
    return std::string(out, size);
}

}  // namespace

TEST_CASE("hf_fault_where: the guest function is the last one at or below the native pc, inside the library") {
    CHECK(fw::Find(kMap, 0x1000)->guest == 0x00bfa83c);
    CHECK(fw::Find(kMap, 0x13ff)->guest == 0x00bfa83c);
    CHECK(fw::Find(kMap, 0x1400)->guest == 0x00bfa6c0);
    CHECK(fw::Find(kMap, 0x2abc)->guest == 0x0111e001);
    CHECK(fw::Find(kMap, 0x0fff) == nullptr);  // below the library: the app's own code
    CHECK(fw::Find(kMap, 0x3000) == nullptr);  // past it
    CHECK(fw::Find(fw::Map{}, 0x1000) == nullptr);  // no library known
}

TEST_CASE("hf_fault_where: a fault in the game's code names the function and its callers") {
    const std::uintptr_t returns[] = {0x1458, 0x2010};
    CHECK(Where(kMap, 0x11a4, returns, 2) ==
          "mh4n: in the game's code at 0x00bfa83c +0x1a4; called from 0x00bfa6c0 +0x58, 0x0111e000 (thumb) +0x10\n");
}

TEST_CASE("hf_fault_where: a fault in the app's own code says so, and still names the game's callers") {
    const std::uintptr_t returns[] = {0x9000, 0x1458};
    CHECK(Where(kMap, 0x8000, returns, 2) ==
          "mh4n: in the app's own code (native 0x0000000000008000), not the game's; called from the app's own code, "
          "0x00bfa6c0 +0x58\n");
}

TEST_CASE("hf_fault_where: without a code library only the native pc is told") {
    CHECK(Where(fw::Map{}, 0x11a4, nullptr, 0) ==
          "mh4n: the game's code is not known here (no code library); native pc 0x00000000000011a4\n");
}

TEST_CASE("hf_fault_where: the registers as last stored, r0 to r15") {
    std::uint32_t regs[16];
    for (std::uint32_t i = 0; i < 16; ++i) regs[i] = 0x10u * i;
    regs[13] = 0x0ffffe80;
    regs[14] = 0x00bfa874;
    char out[512];
    const std::size_t size = fw::FormatRegisters(out, sizeof out, regs);
    CHECK(std::string(out, size) ==
          "mh4n: the guest's registers as last stored: r0 0x00000000 r1 0x00000010 r2 0x00000020 r3 0x00000030 "
          "r4 0x00000040 r5 0x00000050 r6 0x00000060 r7 0x00000070 r8 0x00000080 r9 0x00000090 r10 0x000000a0 "
          "r11 0x000000b0 r12 0x000000c0 sp 0x0ffffe80 lr 0x00bfa874 pc 0x000000f0\n");
}

TEST_CASE("hf_fault_where: a short buffer is filled and never overrun") {
    char small[24 + 8];
    std::memset(small, '#', sizeof small);
    const std::uintptr_t returns[] = {0x1458};
    const std::size_t size = fw::FormatWhere(small, 24, kMap, 0x11a4, returns, 1);
    CHECK(size == 24);
    CHECK(std::string(small, 24) == "mh4n: in the game's code");
    CHECK(small[24] == '#');
}

namespace {

// A made-up stack of 64-bit words at native 0x7000; frames are [previous fp, return address] pairs.
struct FakeStack {
    std::uint64_t words[64] = {};
    std::uintptr_t base = 0x7000;
    bool Read(std::uintptr_t at, std::uint64_t* two) const {
        if (at < base || at + 16 > base + sizeof words || at % 8 != 0) return false;
        std::memcpy(two, reinterpret_cast<const char*>(words) + (at - base), 16);
        return true;
    }
    void Frame(std::uintptr_t at, std::uint64_t previous, std::uint64_t ret) {
        words[(at - base) / 8] = previous;
        words[(at - base) / 8 + 1] = ret;
    }
};

std::size_t Walk(const FakeStack& stack, std::uintptr_t fp, std::uintptr_t sp, std::uintptr_t* out, std::size_t max) {
    return fw::WalkFrames(fp, sp, [&](std::uintptr_t at, std::uint64_t* two) { return stack.Read(at, two); }, out,
                          max);
}

}  // namespace

TEST_CASE("hf_fault_where: the frame chain gives each frame's return address, up the stack") {
    FakeStack stack;
    stack.Frame(0x7010, 0x7040, 0x1458);
    stack.Frame(0x7040, 0x7080, 0x2010);
    stack.Frame(0x7080, 0, 0x1100);  // the chain's end
    std::uintptr_t out[8];
    REQUIRE(Walk(stack, 0x7010, 0x7000, out, 8) == 3);
    CHECK(out[0] == 0x1458);
    CHECK(out[1] == 0x2010);
    CHECK(out[2] == 0x1100);
}

TEST_CASE("hf_fault_where: the walk stops at a frame below the last, misaligned, unreadable, far off or at max") {
    FakeStack stack;
    std::uintptr_t out[8];
    stack.Frame(0x7010, 0x7008, 0x1458);  // the next frame is lower: a broken chain
    CHECK(Walk(stack, 0x7010, 0x7000, out, 8) == 1);
    stack.Frame(0x7010, 0x7043, 0x1458);  // misaligned
    CHECK(Walk(stack, 0x7010, 0x7000, out, 8) == 1);
    stack.Frame(0x7010, 0x9000, 0x1458);  // past the readable stack
    CHECK(Walk(stack, 0x7010, 0x7000, out, 8) == 1);
    CHECK(Walk(stack, 0x7010, 0x7018, out, 8) == 0);   // fp below sp
    CHECK(Walk(stack, 0x7010 + (16u << 20), 0x7000, out, 8) == 0);  // more than 8 MiB above sp
    stack.Frame(0x7010, 0x7040, 0x1458);
    stack.Frame(0x7040, 0x7080, 0x2010);
    stack.Frame(0x7080, 0, 0x1100);
    CHECK(Walk(stack, 0x7010, 0x7000, out, 2) == 2);   // max
    CHECK(Walk(stack, 0, 0x7000, out, 8) == 0);         // no frame pointer
}

// ---- (1.1.2) the crash report's additions: the memory around the access, the guest threads, the native registers ---

namespace {

std::string MemoryLine(std::uint64_t label, int digits, const std::uint8_t* bytes, const char* why_not, bool mark) {
    char out[128];
    return std::string(out, fw::FormatMemoryLine(out, sizeof out, label, digits, bytes, why_not, mark));
}

// Memory readable in [lo, hi), each byte the low byte of its address.
struct FakeMemory {
    std::uintptr_t lo = 0, hi = 0;
    bool Read(std::uintptr_t at, std::uint8_t* out) const {
        if (at < lo || at + 16 > hi) return false;
        for (std::uintptr_t i = 0; i < 16; ++i) out[i] = static_cast<std::uint8_t>(at + i);
        return true;
    }
};

std::string Dump(std::uintptr_t at, std::uintptr_t lo, std::uintptr_t hi, std::uintptr_t base, int digits,
                 const FakeMemory& memory) {
    std::string out;
    fw::DumpAround(
        at, lo, hi, base, digits, 64, 64, "(outside)",
        [&](std::uintptr_t address, std::uint8_t* bytes) { return memory.Read(address, bytes); },
        [&](const char* text, std::size_t n) { out.append(text, n); });
    return out;
}

std::string Lines(const std::string& text) {
    std::string out;
    for (char c : text) out += c == '\n' ? '|' : c;
    return out;
}

}  // namespace

TEST_CASE("hf_fault_where: a memory line shows its 16 bytes in hex and as text, or why it can't") {
    std::uint8_t bytes[16];
    for (int i = 0; i < 16; ++i) bytes[i] = static_cast<std::uint8_t>(0x30 + i);
    CHECK(MemoryLine(0x08001230, 8, bytes, "", true) ==
          "> 0x08001230: 30 31 32 33 34 35 36 37-38 39 3a 3b 3c 3d 3e 3f  |0123456789:;<=>?|\n");
    bytes[0] = 0x00;
    bytes[1] = 0x7f;
    bytes[2] = 0xff;
    CHECK(MemoryLine(0x08001240, 8, bytes, "", false) ==
          "  0x08001240: 00 7f ff 33 34 35 36 37-38 39 3a 3b 3c 3d 3e 3f  |...3456789:;<=>?|\n");
    CHECK(MemoryLine(0x08001270, 8, nullptr, "(not readable)", false) == "  0x08001270: (not readable)\n");
}

TEST_CASE("hf_fault_where: the memory around an access, 64 bytes each way, with unreadable spans said so") {
    // the guest's memory at host 0x10000; only guest 0x1000-0x102f can be read; the access at guest 0x1034
    const FakeMemory memory{0x11000, 0x11030};
    const std::string dump = Dump(0x11034, 0x10000, 0x110000, 0x10000, 8, memory);
    CHECK(Lines(dump) ==
          "  0x00000ff0: (not readable)|"
          "  0x00001000: 00 01 02 03 04 05 06 07-08 09 0a 0b 0c 0d 0e 0f  |................||"
          "  0x00001010: 10 11 12 13 14 15 16 17-18 19 1a 1b 1c 1d 1e 1f  |................||"
          "  0x00001020: 20 21 22 23 24 25 26 27-28 29 2a 2b 2c 2d 2e 2f  | !\"#$%&'()*+,-./||"
          "> 0x00001030: (not readable)|"
          "  0x00001040: (not readable)|"
          "  0x00001050: (not readable)|"
          "  0x00001060: (not readable)|"
          "  0x00001070: (not readable)|");
}

TEST_CASE("hf_fault_where: lines outside the memory are not read, and the labels wrap to the guest's 32 bits") {
    const FakeMemory none;
    // an access at guest 0x10: the three lines below the memory's start are outside it
    const std::string low = Dump(0x10010, 0x10000, 0x20000, 0x10000, 8, none);
    CHECK(low.find("  0xffffffd0: (outside)\n  0xffffffe0: (outside)\n  0xfffffff0: (outside)\n"
                   "  0x00000000: (not readable)\n> 0x00000010: (not readable)\n") == 0);
    // past the memory's end
    const std::string high = Dump(0x1fff8, 0x10000, 0x20000, 0x10000, 8, none);
    CHECK(high.find("> 0x0000fff0: (not readable)\n  0x00010000: (outside)\n") != std::string::npos);
    // the host's own addresses (a host fault near 0): no line below address 0, 16 digits
    const std::string host = Dump(0x20, 0, ~static_cast<std::uintptr_t>(0), 0, 16, none);
    CHECK(host.find("  0x0000000000000000: (not readable)\n  0x0000000000000010: (not readable)\n"
                    "> 0x0000000000000020: (not readable)\n") == 0);
    // and none past the top of the address space
    const std::uintptr_t top = ~static_cast<std::uintptr_t>(0);
    const std::string end = Dump(top - 0x8, 0, top, 0, 16, none);
    CHECK(end.find("> 0xfffffffffffffff0: (outside)\n") != std::string::npos);
    CHECK(end.back() == '\n');
}

namespace {

std::string ThreadLine(const fw::ThreadFacts& f) {
    char out[256];
    return std::string(out, fw::FormatThread(out, sizeof out, f));
}

}  // namespace

TEST_CASE("hf_fault_where: a guest thread's line: its id, name, state, priority, processor and stored registers") {
    fw::ThreadFacts f;
    f.id = 5;
    f.name = "mh4u-0x00100abc";
    f.state = "WaitArb";
    f.wait_address = 0x08123450;
    f.priority = 48;
    f.processor = 1;
    f.has_registers = true;
    f.pc = 0x00123456;
    f.lr = 0x00bfa874;
    f.sp = 0x0ffffe80;
    CHECK(ThreadLine(f) == "  thread 5 \"mh4u-0x00100abc\": WaitArb at 0x08123450, priority 48, processor 1, "
                           "pc 0x00123456 lr 0x00bfa874 sp 0x0ffffe80\n");
    fw::ThreadFacts g;
    g.id = 1;
    g.name = "a\nb";
    g.state = "Running";
    g.processor = -2;
    g.current = true;
    CHECK(ThreadLine(g) == "  thread 1 \"a?b\": Running, priority 0, processor -2, no registers yet, its core's current\n");
    const std::string long_name(80, 'n');
    g.name = long_name.c_str();
    CHECK(ThreadLine(g).find("\"" + std::string(48, 'n') + "\": ") != std::string::npos);
}

TEST_CASE("hf_fault_where: the native registers at the stop") {
    static const char* const names[2] = {"x0", "x1"};
    const std::uintptr_t values[2] = {1, 0xdeadbeef};
    char out[256];
    const std::size_t size = fw::FormatNativeRegisters(out, sizeof out, names, values, 2, 0x7000, 0x1234);
    CHECK(std::string(out, size) ==
          "mh4n: the native registers at the stop: x0 0x0000000000000001 x1 0x00000000deadbeef sp 0x0000000000007000 "
          "pc 0x0000000000001234\n");
}
