// Heavenfall: a draw's vertices taken from a copy an earlier draw of the same recording made in the vertex ring.
//
// Every accelerated draw copies the range of guest memory its vertices are in (its smallest to largest index) into the
// vertex ring (DrawImpl, VertexBuffer::CopyTo). A model drawn twice in one recording (its outline, its shadow, the same
// part again with another material), or a part of a buffer whose whole range was copied already, copied the same bytes
// again. A recording's copies stay in the ring until the GPU has passed its submission, and nothing writes guest memory
// between two draws of one recording that the console's GPU would see: the CPU's writes and the GX engine's fills and
// copies reach the renderer between command lists, and every command list ends its recording (FlushRecording). So a
// buffer whose vertices are inside a copy of this recording, with the same layout, is bound there instead of copied.
//
// Only the bytes after the last vertex differ: zeros after a fresh copy, the next vertices' bytes inside a larger copy.
// Nothing reads them as a vertex (they are kVertexTailPadding, there so that a read past the last attribute stays inside
// the buffer).
#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "mh4n/types.h"

namespace mh4n::gpu::native {

class VertexReuse {
public:
    static constexpr std::size_t kCopies = 64;  // the recording's last copies looked at (a round of replacement)

    // Where in the ring the `vertex_count` vertices at `source` (`source_stride` bytes each in guest memory, `stride` in
    // the ring) already are, copied in `recording`; nothing when no copy of the recording holds them.
    std::optional<u64> Find(u64 recording, const u8* source, u32 source_stride, u32 stride, u32 vertex_count) const {
        if (recording != recording_ || source == nullptr || source_stride == 0 || vertex_count == 0) return std::nullopt;
        for (std::size_t i = 0; i < used_; ++i) {
            const Copy& c = copies_[i];
            if (c.source_stride != source_stride || c.stride != stride || source < c.source) continue;
            const std::size_t gap = static_cast<std::size_t>(source - c.source);
            if (gap % source_stride != 0) continue;
            const std::size_t first = gap / source_stride;
            if (first + vertex_count > c.vertex_count) continue;
            return c.offset + static_cast<u64>(first) * stride;
        }
        return std::nullopt;
    }

    // The vertices at `source` were copied to `offset` in the ring in `recording` (a new recording forgets the others).
    void Remember(u64 recording, const u8* source, u32 source_stride, u32 stride, u32 vertex_count, u64 offset) {
        if (source == nullptr || source_stride == 0 || vertex_count == 0) return;
        if (recording != recording_) {
            recording_ = recording;
            used_ = next_ = 0;
        }
        const Copy c{source, source_stride, stride, vertex_count, offset};
        if (used_ < kCopies) {
            copies_[used_++] = c;
        } else {
            copies_[next_] = c;
            next_ = (next_ + 1) % kCopies;
        }
    }

    std::size_t size() const { return used_; }

private:
    struct Copy {
        const u8* source = nullptr;
        u32 source_stride = 0, stride = 0, vertex_count = 0;
        u64 offset = 0;
    };
    std::array<Copy, kCopies> copies_{};
    std::size_t used_ = 0, next_ = 0;
    u64 recording_ = ~u64{0};
};

}  // namespace mh4n::gpu::native
