// Heavenfall: the composer's dummies prepared once a recording (DrawComposer's set 1).
//
// A texture set bound again (a kept set, or one written earlier in the recording) prepares each of its images for the
// recording first (rhi::PrepareSampledImage: the image's owner and layout looked at under two locks, its use recorded).
// Most of a set's images are the composer's dummies (the cube, the shadow and the 2D stand-ins for the units a draw does
// not use), and nothing changes them inside a recording: they are cleared only at its start (BeginRecording), and are
// never a pass's attachment. So once one has been prepared in a recording, preparing it again there does nothing; the
// textures themselves are still prepared at every bind (one may have been drawn into since).
#pragma once

#include <array>
#include <cstddef>

#include "mh4n/types.h"

namespace mh4n::gpu::native {

class DummyPrepares {
public:
    static constexpr std::size_t kDummies = 3;

    // The composer's dummies (nullptr: none in that place).
    void SetDummies(const void* a, const void* b, const void* c) {
        images_ = {a, b, c};
        prepared_.fill(kNever);
    }
    // `image` is one of the dummies and was prepared in `recording` already: its preparation can be left out.
    bool Prepared(const void* image, u64 recording) const {
        for (std::size_t i = 0; i < kDummies; ++i) {
            if (image != nullptr && images_[i] == image) return prepared_[i] == recording;
        }
        return false;
    }
    // `image` was prepared in `recording` (nothing for an image that is not a dummy).
    void Mark(const void* image, u64 recording) {
        for (std::size_t i = 0; i < kDummies; ++i) {
            if (image != nullptr && images_[i] == image) prepared_[i] = recording;
        }
    }

private:
    static constexpr u64 kNever = ~u64{0};
    std::array<const void*, kDummies> images_{};
    std::array<u64, kDummies> prepared_{kNever, kNever, kNever};
};

}  // namespace mh4n::gpu::native
