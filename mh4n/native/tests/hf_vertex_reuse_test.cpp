// Heavenfall: a draw's vertices are taken from an earlier copy of the same recording only when that copy holds exactly
// those vertices with the same layout (hf_vertex_reuse.h); another recording, another stride, a range past the copy or
// between two vertices copies again. The offsets given read, byte for byte, what a fresh copy would hold.
#include <doctest/doctest.h>

#include <cstring>
#include <vector>

#include "gpu/native/hf_vertex_reuse.h"

using mh4n::u32;
using mh4n::u64;
using mh4n::u8;
using mh4n::gpu::native::VertexReuse;

namespace {

// A copy as VertexBuffer::CopyTo makes it: each vertex's source_stride bytes, then zeros up to stride.
std::vector<u8> CopyOf(const u8* source, u32 source_stride, u32 stride, u32 count) {
    std::vector<u8> out(static_cast<size_t>(stride) * count, 0);
    for (u32 v = 0; v < count; ++v) std::memcpy(out.data() + v * stride, source + v * source_stride, source_stride);
    return out;
}

}  // namespace

TEST_CASE("a range inside a copy of the same recording is read there, byte for byte") {
    std::vector<u8> guest(4096);
    for (size_t i = 0; i < guest.size(); ++i) guest[i] = static_cast<u8>(i * 13 + 7);
    const u32 source_stride = 12, stride = 16;
    std::vector<u8> ring(1 << 16, 0xEE);
    const u64 at = 4096;
    const std::vector<u8> whole = CopyOf(guest.data() + 24, source_stride, stride, 100);
    std::memcpy(ring.data() + at, whole.data(), whole.size());

    VertexReuse reuse;
    reuse.Remember(7, guest.data() + 24, source_stride, stride, 100, at);
    for (u32 first : {0u, 1u, 37u, 99u}) {
        for (u32 count : {1u, 3u}) {
            if (first + count > 100) continue;
            CAPTURE(first);
            CAPTURE(count);
            const u8* source = guest.data() + 24 + first * source_stride;
            const std::optional<u64> found = reuse.Find(7, source, source_stride, stride, count);
            REQUIRE(found.has_value());
            const std::vector<u8> fresh = CopyOf(source, source_stride, stride, count);
            CHECK(std::memcmp(ring.data() + *found, fresh.data(), fresh.size()) == 0);
        }
    }
    CHECK(reuse.Find(7, guest.data() + 24, source_stride, stride, 100) == at);  // the same draw again
}

TEST_CASE("another recording, layout, a range past the copy or between vertices is copied again") {
    std::vector<u8> guest(4096);
    VertexReuse reuse;
    const u8* base = guest.data() + 64;
    reuse.Remember(3, base, 8, 8, 50, 1024);
    CHECK_FALSE(reuse.Find(4, base, 8, 8, 50));        // the next recording
    CHECK_FALSE(reuse.Find(3, base, 8, 16, 50));       // another stride in the ring
    CHECK_FALSE(reuse.Find(3, base, 12, 12, 10));      // another stride in guest memory
    CHECK_FALSE(reuse.Find(3, base, 8, 8, 51));        // one vertex past the copy
    CHECK_FALSE(reuse.Find(3, base + 49 * 8, 8, 8, 2));
    CHECK_FALSE(reuse.Find(3, base - 8, 8, 8, 2));     // before it
    CHECK_FALSE(reuse.Find(3, base + 4, 8, 8, 2));     // between two vertices
    CHECK_FALSE(reuse.Find(3, nullptr, 8, 8, 2));
    CHECK_FALSE(reuse.Find(3, base, 8, 8, 0));
    CHECK(reuse.Find(3, base + 49 * 8, 8, 8, 1) == 1024 + 49 * 8);

    reuse.Remember(4, base + 1000, 8, 8, 10, 0);  // a new recording forgets the copies of the last
    CHECK(reuse.size() == 1);
    CHECK_FALSE(reuse.Find(4, base, 8, 8, 1));
    CHECK(reuse.Find(4, base + 1000, 8, 8, 10) == 0u);
}

TEST_CASE("past kCopies copies the oldest goes first") {
    std::vector<u8> guest(1 << 16);
    VertexReuse reuse;
    for (u32 i = 0; i < VertexReuse::kCopies + 1; ++i) {
        reuse.Remember(1, guest.data() + i * 256, 4, 4, 16, i * 64);
    }
    CHECK(reuse.size() == VertexReuse::kCopies);
    CHECK_FALSE(reuse.Find(1, guest.data(), 4, 4, 16));  // (replaced by the last)
    CHECK(reuse.Find(1, guest.data() + 256, 4, 4, 16) == 64u);
    CHECK(reuse.Find(1, guest.data() + VertexReuse::kCopies * 256, 4, 4, 16) == VertexReuse::kCopies * 64u);
}
