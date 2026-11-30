// Heavenfall: the texture cache's index (TextureCache::Config::index): every lookup by key goes through a hash table
// beside the ordered map, and the answers are the map's: entries made, let go (Sweep, an unreadable memory) and made
// again, Insert, Pixels, Clear.
#include <doctest/doctest.h>

#include <cstring>
#include <optional>
#include <vector>

#include "gpu/texture/cache.h"
#include "mh4n/gpu.h"

using namespace mh4n;
using namespace mh4n::gpu::texture;

namespace {

constexpr u32 kFcram = 0x20000000;

// FCRAM's first megabyte, all of it readable; `unmapped` takes a range away.
class FlatHost final : public gpu::Host {
public:
    std::vector<u8> bytes = std::vector<u8>(1 << 20);
    u32 unmapped_lo = 0, unmapped_hi = 0;
    u8* PhysicalPointer(u32 paddr, u32 size) override {
        const u64 end = u64{paddr} + (size != 0 ? size : 1);
        if (paddr < kFcram || end > kFcram + bytes.size()) return nullptr;
        if (paddr < unmapped_hi && unmapped_lo < end) return nullptr;
        return bytes.data() + (paddr - kFcram);
    }
    std::optional<u32> VirtualToPhysical(u32) override { return std::nullopt; }
    void SignalInterrupt(gpu::Interrupt, u64) override {}
    void Post(std::function<void()> work) override { work(); }
};

// An 8x8 I8 texture (64 bytes) at `paddr`, its texels `seed`, seed + 1, ...
void Place(FlatHost& host, u32 paddr, u8 seed) {
    for (u32 i = 0; i < 64; ++i) host.bytes[paddr - kFcram + i] = static_cast<u8>(seed + i);
}

CacheKey Key(u32 paddr) { return CacheKey{paddr, Format::I8, 8, 8}; }

TextureCache::Config Indexed(bool on) {
    TextureCache::Config c;
    c.check_all_on_notify = false;
    c.index = on;
    return c;
}

}  // namespace

TEST_CASE("the index finds what the map holds, and forgets what it lets go") {
    FlatHost host;
    TextureCache cache(host, Indexed(true));
    for (u32 i = 0; i < 200; ++i) {
        Place(host, kFcram + 0x100 * i, static_cast<u8>(i));
        REQUIRE(cache.Get(Key(kFcram + 0x100 * i)) != nullptr);
    }
    CHECK(cache.size() == 200);
    CHECK(cache.indexed() == 200);
    CHECK(cache.stats().misses == 200);
    // found again, the same entry, without a decode
    const CachedTexture* again = cache.Get(Key(kFcram + 0x100 * 77));
    REQUIRE(again != nullptr);
    CHECK(again->key == Key(kFcram + 0x100 * 77));
    CHECK(cache.stats().hits == 1);
    CHECK(cache.Has(Key(kFcram + 0x100 * 199)));
    CHECK_FALSE(cache.Has(Key(kFcram + 0x100 * 200)));

    // 150 frames on, only the first 10 asked for: the rest go (Sweep), and are decoded again when asked for
    for (int f = 0; f < 150; ++f) cache.NextFrame();
    for (u32 i = 0; i < 10; ++i) REQUIRE(cache.Get(Key(kFcram + 0x100 * i)) != nullptr);
    CHECK(cache.Sweep(100, 100) == 190);
    CHECK(cache.size() == 10);
    CHECK(cache.indexed() == 10);
    const u64 misses = cache.stats().misses;
    const CachedTexture* back = cache.Get(Key(kFcram + 0x100 * 150));
    REQUIRE(back != nullptr);
    CHECK(cache.stats().misses == misses + 1);
    CHECK(back->generation == 201);  // a new one, never an old entry's
    CHECK(cache.indexed() == cache.size());

    // memory gone: the entry goes from both
    cache.OnFlush(kFcram + 0x100 * 3, 64);
    host.unmapped_lo = kFcram + 0x100 * 3, host.unmapped_hi = kFcram + 0x100 * 3 + 64;
    CHECK(cache.Get(Key(kFcram + 0x100 * 3)) == nullptr);
    CHECK_FALSE(cache.Has(Key(kFcram + 0x100 * 3)));
    CHECK(cache.indexed() == cache.size());

    cache.Clear();
    CHECK(cache.indexed() == 0);
    CHECK(cache.Get(Key(kFcram)) != nullptr);
    CHECK(cache.indexed() == 1);
}

TEST_CASE("Insert, Pixels and ReleasePixels find their entries through the index") {
    FlatHost host;
    Place(host, kFcram + 0x400, 9);
    TextureCache reference(host, Indexed(false));
    const CachedTexture* decoded = reference.Get(Key(kFcram + 0x400));
    REQUIRE(decoded != nullptr);
    const u64 hash = decoded->content_hash;
    std::vector<u8> pixels = decoded->rgba8;

    TextureCache cache(host, Indexed(true));
    CHECK(cache.Insert(Key(kFcram + 0x400), hash, std::vector<u8>(pixels)));
    CHECK(cache.indexed() == 1);
    CHECK_FALSE(cache.Insert(Key(kFcram + 0x400), hash, std::vector<u8>(pixels)));  // there already
    const CachedTexture* got = cache.Get(Key(kFcram + 0x400));
    REQUIRE(got != nullptr);
    CHECK(got->rgba8 == pixels);
    cache.ReleasePixels(Key(kFcram + 0x400));
    CHECK(cache.Get(Key(kFcram + 0x400))->rgba8.empty());
    const CachedTexture* again = cache.Pixels(Key(kFcram + 0x400));
    REQUIRE(again != nullptr);
    CHECK(again->rgba8 == pixels);
    CHECK(cache.Pixels(Key(kFcram + 0x800)) != nullptr);  // not there: a Get
    CHECK(cache.indexed() == 2);
}

TEST_CASE("with and without the index the cache gives the same answers") {
    FlatHost host;
    TextureCache with(host, Indexed(true)), without(host, Indexed(false));
    for (u32 round = 0; round < 3; ++round) {
        for (u32 i = 0; i < 64; ++i) {
            const u32 at = kFcram + 0x100 * ((i * 37) % 64);
            if (round == 1 && i % 5 == 0) {
                Place(host, at, static_cast<u8>(i + round));
                with.OnFlush(at, 64);
                without.OnFlush(at, 64);
            }
            const CachedTexture* a = with.Get(Key(at));
            const CachedTexture* b = without.Get(Key(at));
            REQUIRE(a != nullptr);
            REQUIRE(b != nullptr);
            CHECK(a->generation == b->generation);
            CHECK(a->content_hash == b->content_hash);
            CHECK(a->rgba8 == b->rgba8);
        }
        with.NextFrame();
        without.NextFrame();
    }
    CHECK(with.stats().hits == without.stats().hits);
    CHECK(with.stats().misses == without.stats().misses);
    CHECK(with.stats().redecodes == without.stats().redecodes);
    CHECK(without.indexed() == 0);
}
