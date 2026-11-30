// Heavenfall: the windows of the physical view a thread found mapped, so that GuestMemory::PhysicalPointer answers
// again without its lock (the renderer asks several times a draw: the command lists, the vertex and index data, the
// textures' spot checks).
//
// A window is a physical range [lo, hi) that lies inside one area of the physical view (VRAM, DSP RAM, FCRAM through
// the linear heap) and was completely mapped when it was remembered, and the host address of its first byte. It is
// remembered with the count of the guest memory's changes that can take a mapping away (GuestMemory's
// `phys_changes_`: every Unmap and SetLinearHeapArea) and the guest memory's own number: once either differs,
// every window is forgotten. Each thread has its own (no lock, no atomic between threads).
//
// While the count is unchanged a window is still mapped, as PhysicalPointer would say under its lock. A pointer handed
// out just before an Unmap is the same race as one handed out under the lock just before it: the caller reads through
// it after the lock is gone either way (the pages are given back to the system only after the count has moved).
#pragma once

#include <array>
#include <cstddef>

#include "mh4n/types.h"

namespace mh4n {

struct PhysicalWindow {
    u64 lo = 0;          // the first physical address
    u64 hi = 0;          // one past the last
    u8* host = nullptr;  // the host address of `lo`
};

class PhysicalWindows {
public:
    static constexpr std::size_t kWindows = 4;  // VRAM, the FCRAM blocks the renderer reads, DSP RAM

    // The host address of [paddr, end) when a window of `owner` remembered at `changes` holds all of it, else nullptr.
    u8* Find(u64 owner, u64 changes, u64 paddr, u64 end) const {
        if (owner != owner_ || changes != changes_) {
            return nullptr;
        }
        for (std::size_t i = 0; i < count_; ++i) {
            const PhysicalWindow& w = windows_[i];
            if (paddr >= w.lo && end <= w.hi) {
                return w.host + (paddr - w.lo);
            }
        }
        return nullptr;
    }

    // Remembers `window`, found mapped while the count was `changes`; the windows of another owner or count are
    // forgotten first. A full list replaces its oldest.
    void Remember(u64 owner, u64 changes, const PhysicalWindow& window) {
        if (owner != owner_ || changes != changes_) {
            owner_ = owner;
            changes_ = changes;
            count_ = 0;
            next_ = 0;
        }
        if (window.hi <= window.lo || window.host == nullptr) {
            return;
        }
        if (count_ < kWindows) {
            windows_[count_++] = window;
            return;
        }
        windows_[next_] = window;
        next_ = (next_ + 1) % kWindows;
    }

    std::size_t size() const { return count_; }

private:
    u64 owner_ = 0;  // 0: no guest memory (their numbers start at 1)
    u64 changes_ = 0;
    std::array<PhysicalWindow, kWindows> windows_{};
    std::size_t count_ = 0, next_ = 0;
};

}  // namespace mh4n
