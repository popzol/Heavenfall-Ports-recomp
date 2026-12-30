#pragma once
#include <atomic>
namespace mh4n::save_activity {
inline std::atomic<unsigned long long> writes{};
inline std::atomic<int> writers{};
inline std::atomic<bool> saved_system{};
// Enclose mutations without an open DiskFile, including Windows rename-on-delete.
struct Change {
    Change() { ++writers; }
    ~Change() { ++writes; --writers; }
};
}
