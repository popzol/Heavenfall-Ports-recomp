// Heavenfall (B370): a bad guest access names where it happened in the game's terms (mh4n/hf_fault_where.h): the
// guest function whose native code faulted, the guest functions it was called from, or that the fault was in the
// app's own code; and the guest registers as last stored. Before, the report gave only the address and the last LR
// the recompiled code stored, which can be many calls old.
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
