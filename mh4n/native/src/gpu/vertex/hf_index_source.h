// Heavenfall: an indexed draw's index list packed straight from guest memory (VertexLoader::SetIndicesFromSource).
//
// LoadInto read the indices into a 32-bit list (for their range), PackList looked for the largest and, where a restart
// is always on, for the restart value in that list, and packed it again into the narrowest type the device takes; the
// renderer then copied the packed list into its ring. For a draw whose list is used as it is (not a fan made a list, not
// a list the vertex-stage fix-up reads, LoadedDraw::indices_deferred), the same bytes come from one pass over the source
// for the range and one copy: an 8-bit list kept 8-bit and a 16-bit list are their source's bytes (little-endian, as
// PackList writes them), and the restart value is in the list exactly when it is the largest index (it is the largest
// value of its type).
#pragma once

#include <algorithm>
#include <cstring>
#include <vector>

#include "mh4n/types.h"

namespace mh4n::gpu::vertex {

struct IndexRange {
    u32 lo = 0;
    u32 hi = 0;
};

// The smallest and largest of `n` indices (n > 0), 16-bit little-endian or 8-bit. (One loop for each size, without a
// test inside: the compiler vectorizes them.)
inline IndexRange ScanIndexRange(const u8* p, u32 n, bool u16) {
    u32 lo = 0xFFFFFFFFu, hi = 0;
    if (u16) {
        for (u32 i = 0; i < n; ++i) {
            const u32 v = static_cast<u32>(p[2 * i]) | (static_cast<u32>(p[2 * i + 1]) << 8);
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
    } else {
        for (u32 i = 0; i < n; ++i) {
            const u32 v = p[i];
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
    }
    return IndexRange{lo, hi};
}

// The index data PackList makes of the `n` indices at `p` whose largest is `hi`: its index size in bytes (1, 2 or 4),
// written into `out`, and whether 8-bit indices were widened and whether the restart value widened them.
struct SourcePacking {
    u32 index_size = 2;
    bool widened_u8 = false;
    bool restart_widened = false;
};

inline SourcePacking PackIndexSource(const u8* p, u32 n, bool source_u16, bool native_u8, bool restart_always_on, u32 hi,
                                     std::vector<u8>& out) {
    SourcePacking k;
    k.index_size = !source_u16 && native_u8 ? 1 : 2;  // (a 16 or 8-bit source never needs 32 bits for its values)
    k.widened_u8 = !source_u16 && k.index_size != 1;
    if (restart_always_on && hi == (k.index_size == 1 ? 0xFFu : 0xFFFFu)) {
        k.index_size *= 2;
        k.restart_widened = true;
    }
    out.resize(static_cast<std::size_t>(n) * k.index_size);
    u8* put = out.data();
    const u32 source_size = source_u16 ? 2 : 1;
    if (k.index_size == source_size) {
        std::memcpy(put, p, static_cast<std::size_t>(n) * source_size);
    } else if (source_u16) {  // 16 to 32 bits (the restart value in a 16-bit list)
        for (u32 i = 0; i < n; ++i) {
            const u32 v = static_cast<u32>(p[2 * i]) | (static_cast<u32>(p[2 * i + 1]) << 8);
            std::memcpy(put + 4 * static_cast<std::size_t>(i), &v, 4);
        }
    } else {  // 8 to 16 bits
        for (u32 i = 0; i < n; ++i) {
            const u16 v = p[i];
            std::memcpy(put + 2 * static_cast<std::size_t>(i), &v, 2);
        }
    }
    return k;
}

}  // namespace mh4n::gpu::vertex
