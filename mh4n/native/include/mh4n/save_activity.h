#pragma once
#include <atomic>
namespace mh4n::save_activity {
inline std::atomic<unsigned long long> writes{};
inline std::atomic<int> writers{};
}
