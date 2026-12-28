// The game thread starts one entry on Continue -> village. The display may finish that
// entry, never a later one. The low bit allows input to end the transition once
// the display sees a 3D scene, even if it missed the loading art.
#pragma once

#include <atomic>
#include <cstdint>

namespace mh4n::village {

inline std::atomic<std::uint32_t> state{0};

inline void Begin() {
    static std::uint32_t next = 0;  // game thread only
    next += 2;
    state.store(next, std::memory_order_relaxed);
}
inline void Cancel() { state.store(0, std::memory_order_relaxed); }
inline std::uint32_t Current() { return state.load(std::memory_order_relaxed) & ~1u; }
inline bool World(std::uint32_t entry) {
    auto expected = entry;
    return state.compare_exchange_strong(expected, entry | 1u, std::memory_order_relaxed) || expected == (entry | 1u);
}
inline void Loading(std::uint32_t entry) {
    auto expected = entry | 1u;
    state.compare_exchange_strong(expected, entry, std::memory_order_relaxed);
}
inline void Finish(std::uint32_t entry) {
    auto expected = state.load(std::memory_order_relaxed);
    if ((expected & ~1u) == entry) state.compare_exchange_strong(expected, 0, std::memory_order_relaxed);
}
inline void OnInput() {
    auto expected = state.load(std::memory_order_relaxed);
    if (expected & 1u) state.compare_exchange_strong(expected, 0, std::memory_order_relaxed);
}

}  // namespace mh4n::village
