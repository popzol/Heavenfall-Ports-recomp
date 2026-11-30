// Heavenfall: GuestMemory::PhysicalPointer's windows (mh4n/physical_windows.h): the answers are those of the lock's
// lookup, and the lock is taken once for a window and again after anything that can take a mapping away.
#include <doctest/doctest.h>

#include <atomic>
#include <cstdlib>
#include <memory>
#include <thread>

#include "mh4n/memory.h"
#include "mh4n/physical_windows.h"

using namespace mh4n;

namespace {

constexpr MemPerm RW = MemPerm::ReadWrite;

std::unique_ptr<GuestMemory> MakeMemory() {
    auto memory = GuestMemory::Create();
    REQUIRE(memory != nullptr);
    return memory;
}

}  // namespace

TEST_CASE("PhysicalWindows: a window holds the ranges inside it, of its owner and count only") {
    PhysicalWindows w;
    u8 bytes[64] = {};
    w.Remember(1, 5, PhysicalWindow{0x1000, 0x1040, bytes});
    CHECK(w.Find(1, 5, 0x1000, 0x1040) == bytes);
    CHECK(w.Find(1, 5, 0x1010, 0x1011) == bytes + 0x10);
    CHECK(w.Find(1, 5, 0x0FFF, 0x1001) == nullptr);  // starts before it
    CHECK(w.Find(1, 5, 0x1030, 0x1041) == nullptr);  // runs past its end
    CHECK(w.Find(1, 6, 0x1000, 0x1001) == nullptr);  // another count
    CHECK(w.Find(2, 5, 0x1000, 0x1001) == nullptr);  // another memory
    // a new count forgets every window
    w.Remember(1, 6, PhysicalWindow{0x2000, 0x2010, bytes});
    CHECK(w.size() == 1);
    CHECK(w.Find(1, 6, 0x1000, 0x1001) == nullptr);
    CHECK(w.Find(1, 6, 0x2000, 0x2010) == bytes);
    // an empty window is not kept
    w.Remember(1, 6, PhysicalWindow{0x3000, 0x3000, bytes});
    CHECK(w.size() == 1);
}

TEST_CASE("PhysicalWindows: a full list replaces its oldest") {
    PhysicalWindows w;
    u8 bytes[16] = {};
    for (u64 i = 0; i < PhysicalWindows::kWindows + 1; ++i) {
        w.Remember(1, 1, PhysicalWindow{0x1000 * (i + 1), 0x1000 * (i + 1) + 16, bytes});
    }
    CHECK(w.size() == PhysicalWindows::kWindows);
    CHECK(w.Find(1, 1, 0x1000, 0x1001) == nullptr);  // the first went
    for (u64 i = 1; i < PhysicalWindows::kWindows + 1; ++i) {
        CHECK(w.Find(1, 1, 0x1000 * (i + 1), 0x1000 * (i + 1) + 1) == bytes);
    }
}

TEST_CASE("PhysicalPointer: a window is looked up under the lock once, and the answers stay the lock's") {
    auto memory = MakeMemory();
    u8* base = memory->Base();
    const u64 before = memory->PhysicalLookups();
    CHECK(memory->PhysicalPointer(0x18000100, 16) == base + 0x1F000100);
    const u64 first = memory->PhysicalLookups();
    CHECK(first == before + 1);
    // the rest of VRAM is the same window: no lookup under the lock
    CHECK(memory->PhysicalPointer(0x18000000, 0x600000) == base + 0x1F000000);
    CHECK(memory->PhysicalPointer(0x185FFFFF, 1) == base + 0x1F5FFFFF);
    CHECK(memory->PhysicalPointer(0x18000000, 0) == base + 0x1F000000);
    CHECK(memory->PhysicalLookups() == first);
    // past its end: the lock's answer
    CHECK(memory->PhysicalPointer(0x185FFFFF, 2) == nullptr);
    CHECK(memory->PhysicalPointer(0x18600000, 0) == nullptr);
}

TEST_CASE("PhysicalPointer: an Unmap takes the window away") {
    auto memory = MakeMemory();
    u8* base = memory->Base();
    memory->SetLinearHeapArea(kLinearHeapVaddr);
    REQUIRE(memory->Map(0x14100000, 0x3000, RW, MemState::Continuous, 0x20100000) == 0);
    CHECK(memory->PhysicalPointer(0x20100000, 0x3000) == base + 0x14100000);
    CHECK(memory->PhysicalPointer(0x20101000, 16) == base + 0x14101000);
    REQUIRE(memory->Unmap(0x14101000, 0x1000) == 0);
    CHECK(memory->PhysicalPointer(0x20101000, 16) == nullptr);
    CHECK(memory->PhysicalPointer(0x20100000, 0x3000) == nullptr);
    CHECK(memory->PhysicalPointer(0x20100000, 0x1000) == base + 0x14100000);
    CHECK(memory->PhysicalPointer(0x20102000, 0x1000) == base + 0x14102000);
}

TEST_CASE("PhysicalPointer: a window spans the blocks mapped next to each other") {
    auto memory = MakeMemory();
    u8* base = memory->Base();
    memory->SetLinearHeapArea(kLinearHeapVaddr);
    // two blocks that do not merge (other states), one after the other
    REQUIRE(memory->Map(0x14100000, 0x1000, RW, MemState::Continuous, 0x20100000) == 0);
    REQUIRE(memory->Map(0x14101000, 0x1000, RW, MemState::Private, 0x20101000) == 0);
    CHECK(memory->PhysicalPointer(0x20100800, 0x1000) == base + 0x14100800);
    const u64 lookups = memory->PhysicalLookups();
    CHECK(memory->PhysicalPointer(0x20100000, 0x2000) == base + 0x14100000);
    CHECK(memory->PhysicalPointer(0x20101FFF, 1) == base + 0x14101FFF);
    CHECK(memory->PhysicalLookups() == lookups);
    // the page after them is not mapped
    CHECK(memory->PhysicalPointer(0x20101FFF, 2) == nullptr);
}

TEST_CASE("PhysicalPointer: another linear heap area takes the FCRAM windows away") {
    auto memory = MakeMemory();
    u8* base = memory->Base();
    memory->SetLinearHeapArea(kLinearHeapVaddr);
    REQUIRE(memory->Map(0x14000000, 0x1000, RW, MemState::Continuous, 0x20000000) == 0);
    REQUIRE(memory->Map(0x30000000, 0x1000, RW, MemState::Continuous, 0x20000000) == 0);
    CHECK(memory->PhysicalPointer(0x20000000, 16) == base + 0x14000000);
    memory->SetLinearHeapArea(kNewLinearHeapVaddr);
    CHECK(memory->PhysicalPointer(0x20000000, 16) == base + 0x30000000);
}

TEST_CASE("PhysicalPointer: a thread's windows are of one memory") {
    auto a = MakeMemory();
    auto b = MakeMemory();
    a->SetLinearHeapArea(kLinearHeapVaddr);
    b->SetLinearHeapArea(kLinearHeapVaddr);
    REQUIRE(a->Map(0x14000000, 0x1000, RW, MemState::Continuous, 0x20000000) == 0);
    CHECK(a->PhysicalPointer(0x20000000, 16) == a->Base() + 0x14000000);
    CHECK(b->PhysicalPointer(0x20000000, 16) == nullptr);  // not mapped in b
    CHECK(b->PhysicalPointer(0x18000000, 16) == b->Base() + 0x1F000000);
    CHECK(a->PhysicalPointer(0x18000000, 16) == a->Base() + 0x1F000000);
}

TEST_CASE("PhysicalPointer: another thread sees an Unmap made after its window") {
    auto memory = MakeMemory();
    memory->SetLinearHeapArea(kLinearHeapVaddr);
    REQUIRE(memory->Map(0x14000000, 0x2000, RW, MemState::Continuous, 0x20000000) == 0);
    // one thread asks before and after the Unmap this thread makes (its windows kept between)
    std::atomic<int> step{0};
    u8* before = nullptr;
    u8* after = nullptr;
    std::thread reader([&] {
        before = memory->PhysicalPointer(0x20001000, 16);
        step = 1;
        while (step.load() != 2) std::this_thread::yield();
        after = memory->PhysicalPointer(0x20001000, 16);
    });
    while (step.load() != 1) std::this_thread::yield();
    const bool unmapped = memory->Unmap(0x14001000, 0x1000) == 0;
    step = 2;
    reader.join();
    REQUIRE(unmapped);
    CHECK(before == memory->Base() + 0x14001000);
    CHECK(after == nullptr);
}
