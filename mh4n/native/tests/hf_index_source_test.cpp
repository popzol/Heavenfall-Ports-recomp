// Heavenfall: an indexed draw's index data packed straight from guest memory in one pass (VertexLoader's
// indices from the source, hf_index_source.h) is, byte for byte, what LoadInto made through its 32-bit list: every
// index size, the device's 8-bit indices or not, the restart that widens, strips and lists, with the vertices copied or
// left in guest memory; fans and deferred lists keep the list.
#include <doctest/doctest.h>

#include <cstring>
#include <memory>
#include <optional>
#include <vector>

#include "gpu/pica/regs.h"
#include "gpu/pica/state.h"
#include "gpu/vertex/hf_index_source.h"
#include "gpu/vertex/vertex_loader.h"
#include "mh4n/gpu.h"

using namespace mh4n;
using namespace mh4n::gpu::vertex;
namespace pica = mh4n::gpu::pica;

namespace {

constexpr u32 kBase = 0x20000000;  // FCRAM

class FlatHost final : public gpu::Host {
public:
    std::vector<u8> bytes = std::vector<u8>(1 << 20);
    u8* PhysicalPointer(u32 paddr, u32 size) override {
        const u64 end = u64{paddr} + (size != 0 ? size : 1);
        if (paddr < kBase || end > kBase + bytes.size()) return nullptr;
        return bytes.data() + (paddr - kBase);
    }
    std::optional<u32> VirtualToPhysical(u32) override { return std::nullopt; }
    void SignalInterrupt(gpu::Interrupt, u64) override {}
    void Post(std::function<void()> work) override { work(); }
};

u32 With(u32 word, u32 shift, u32 bits, u32 value) {
    const u32 mask = ((1u << bits) - 1u) << shift;
    return (word & ~mask) | ((value << shift) & mask);
}

// One float4 attribute from one loader (16 bytes a vertex) and one ubyte2 from another (2 bytes), mapped to input
// registers 0 and 1; the vertices at offset 0, the indices at 0x80000.
struct Scene {
    FlatHost host;
    std::unique_ptr<pica::PicaState> state = std::make_unique<pica::PicaState>();
    pica::DrawCall draw;
    Scene() {
        auto& r = state->regs;
        draw.state = state.get();
        draw.vertex_base_address = kBase;
        r[0x201] = With(With(r[0x201], 0, 2, 3), 2, 2, 3);  // attribute 0: float x4
        r[0x201] = With(With(r[0x201], 4, 2, 1), 6, 2, 1);  // attribute 1: ubyte x2
        r[0x202] = With(r[0x202], 28, 4, 1);                // two attributes, none default
        r[0x203] = 0;                                       // loader 0: attribute 0, 16 bytes
        r[0x205] = With(With(r[0x205], 16, 8, 16), 28, 4, 1);
        r[0x206] = 0x40000;                                 // loader 1: attribute 1, 2 bytes
        r[0x207] = With(0, 0, 4, 1);
        r[0x208] = With(With(r[0x208], 16, 8, 2), 28, 4, 1);
        r[pica::reg::kVs + 9] = With(0, 0, 4, 1);           // the vertex shader's last input: 1
        r[pica::reg::kVs + 0xB] = With(0, 4, 4, 1);         // attribute a -> register a
        for (u32 i = 0; i < 0x40000; ++i) host.bytes[i] = static_cast<u8>(i * 7 + 3);
        for (u32 i = 0; i < 0x20000; ++i) host.bytes[0x40000 + i] = static_cast<u8>(i * 5 + 1);
    }
    void Topology(u32 t) { state->regs[pica::reg::kTriangleTopology] = With(0, 8, 2, t); }
    void Indexed(const std::vector<u32>& list, bool u16) {
        draw.kind = pica::DrawKind::Indexed;
        draw.index_u16 = u16;
        draw.index_offset = 0x80000;
        draw.num_vertices = static_cast<u32>(list.size());
        for (size_t i = 0; i < list.size(); ++i) {
            if (u16) {
                host.bytes[0x80000 + 2 * i] = static_cast<u8>(list[i]);
                host.bytes[0x80000 + 2 * i + 1] = static_cast<u8>(list[i] >> 8);
            } else {
                host.bytes[0x80000 + i] = static_cast<u8>(list[i]);
            }
        }
    }
};

// LoadInto with the indices from the source and without; everything the renderer reads afterwards must be the same.
void Compare(Scene& sc, const VertexCaps& caps, bool copy_vertices, bool defer, bool expect_from_source) {
    VertexLoader old_way(caps), new_way(caps);
    old_way.SetIndicesFromSource(false);
    new_way.SetIndicesFromSource(true);
    LoadedDraw a, b;
    for (int twice = 0; twice < 2; ++twice) {  // (the second time with the storage kept from the first)
        old_way.LoadInto(sc.host, sc.draw, a, copy_vertices, defer);
        new_way.LoadInto(sc.host, sc.draw, b, copy_vertices, defer);
        old_way.PackIndices(a);
        new_way.PackIndices(b);
        CHECK(a.status == b.status);
        CHECK(a.topology == b.topology);
        CHECK(a.index_type == b.index_type);
        CHECK(a.index_data == b.index_data);
        CHECK(a.count == b.count);
        CHECK(a.base_vertex == b.base_vertex);
        CHECK(a.first_vertex == b.first_vertex);
        CHECK(a.fan_converted == b.fan_converted);
        CHECK(a.indices_widened_u8 == b.indices_widened_u8);
        CHECK(a.restart_widened == b.restart_widened);
        CHECK(a.indices_deferred == b.indices_deferred);
        REQUIRE(a.buffers.size() == b.buffers.size());
        for (size_t i = 0; i < a.buffers.size(); ++i) {
            CHECK(a.buffers[i].data == b.buffers[i].data);
            CHECK(a.buffers[i].stride == b.buffers[i].stride);
            CHECK(a.buffers[i].vertex_count == b.buffers[i].vertex_count);
            CHECK(a.buffers[i].source == b.buffers[i].source);
            CHECK(a.buffers[i].source_stride == b.buffers[i].source_stride);
        }
        for (size_t i = 0; i < a.attributes.size(); ++i) {
            CHECK(a.attributes[i].binding == b.attributes[i].binding);
            CHECK(a.attributes[i].offset == b.attributes[i].offset);
        }
    }
    CHECK(old_way.counters().restart_widened == new_way.counters().restart_widened);
    CHECK(old_way.counters().draws_loaded == new_way.counters().draws_loaded);
    CHECK(new_way.counters().indices_from_source == (expect_from_source ? 2u : 0u));
}

std::vector<u32> Spread(u32 n, u32 lo, u32 hi, u32 seed) {
    std::vector<u32> v(n);
    u32 x = seed;
    for (u32& i : v) {
        x = x * 1664525u + 1013904223u;
        i = lo + (x >> 8) % (hi - lo + 1);
    }
    v[0] = lo;
    v[n - 1] = hi;
    return v;
}

}  // namespace

TEST_CASE("ScanIndexRange: the smallest and largest of 8 and 16-bit lists") {
    const u8 bytes8[] = {9, 3, 200, 7};
    CHECK(ScanIndexRange(bytes8, 4, false).lo == 3);
    CHECK(ScanIndexRange(bytes8, 4, false).hi == 200);
    const u8 bytes16[] = {0x34, 0x12, 0xFF, 0xFF, 0x00, 0x01};
    CHECK(ScanIndexRange(bytes16, 3, true).lo == 0x100);
    CHECK(ScanIndexRange(bytes16, 3, true).hi == 0xFFFF);
}

TEST_CASE("16-bit lists and strips: packed from the source as through the list") {
    for (u32 topology : {pica::kTopologyList, pica::kTopologyStrip}) {
        for (bool copy : {false, true}) {
            CAPTURE(topology);
            CAPTURE(copy);
            Scene sc;
            sc.Topology(topology);
            sc.Indexed(Spread(3000, 40, 9000, 17), true);
            Compare(sc, VertexCaps{}, copy, false, true);
        }
    }
}

TEST_CASE("8-bit lists: kept 8-bit where the device draws them, else widened, as through the list") {
    for (int variant = 0; variant < 3; ++variant) {
        VertexCaps caps;
        caps.index_uint8 = variant != 1;
        caps.apple = variant == 2;
        CAPTURE(variant);
        Scene sc;
        sc.Indexed(Spread(999, 2, 250, 5), false);
        Compare(sc, caps, false, false, true);
    }
}

TEST_CASE("the restart value widens the list as through the list, and only where a restart is always on") {
    for (bool restart : {false, true}) {
        for (bool u16 : {false, true}) {
            VertexCaps caps;
            caps.primitive_restart_always_on = restart;
            CAPTURE(restart);
            CAPTURE(u16);
            Scene sc;
            sc.Indexed(Spread(300, 0, u16 ? 0xFFFF : 0xFF, 9), u16);
            Compare(sc, caps, false, false, true);
            Scene below;  // one less than the restart value: never widened
            below.Indexed(Spread(300, 0, u16 ? 0xFFFE : 0xFE, 9), u16);
            Compare(below, caps, false, false, true);
        }
    }
}

TEST_CASE("fans made lists, and deferred lists, keep the 32-bit list") {
    VertexCaps no_fans;
    no_fans.triangle_fans = false;
    Scene fan;
    fan.Topology(pica::kTopologyFan);
    fan.Indexed(Spread(50, 10, 500, 3), true);
    Compare(fan, no_fans, false, false, false);
    Scene native_fan;  // a fan the device draws: no list to make, from the source
    native_fan.Topology(pica::kTopologyFan);
    native_fan.Indexed(Spread(50, 10, 500, 3), true);
    Compare(native_fan, VertexCaps{}, false, false, true);
    Scene deferred;
    deferred.Indexed(Spread(400, 10, 5000, 4), true);
    Compare(deferred, VertexCaps{}, false, true, false);
}

TEST_CASE("an unreadable index list is refused the same way") {
    Scene sc;
    sc.Indexed(Spread(10, 0, 9, 1), true);
    sc.draw.index_offset = 0x100000;  // past the host's memory
    Compare(sc, VertexCaps{}, false, false, false);
}
