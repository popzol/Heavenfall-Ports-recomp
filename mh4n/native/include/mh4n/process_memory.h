// The process's and the system's memory, for guest RAM at boot and the renderer's texture budget (4u-native: a long session
// on a 3-4 GB phone). The app's own [mem] line (app_native/perf_hint.c, on a thread of its own) counts the map entries:
// reading /proc/self/maps takes the process's memory map lock, so it is not done here, on the renderer thread.
#pragma once

#include <climits>

#include "mh4n/types.h"

namespace mh4n {

constexpr long MemoryKb(u64 bytes) {
    const u64 kb = bytes / 1024;
    return kb > LONG_MAX ? LONG_MAX : static_cast<long>(kb);
}

struct ProcessMemory {
    long resident_kb = -1;      // resident (Windows: the working set)
    long anon_kb = -1;          // of it, the process's own (Windows: its private bytes)
    long file_kb = -1;          // of it, mapped files (pages the system can drop and read again)
    long available_kb = -1;     // the system's available memory (MemAvailable)
};

ProcessMemory ReadProcessMemory();
// The system's available memory in KB (-1 when unknown); cheap enough every few seconds.
// On Windows check_commit also caps this at the process's remaining commit allowance.
long AvailableMemoryKb(bool check_commit = false);
// The device's memory in MB (0 when unknown).
u64 DeviceMemoryMb();

}  // namespace mh4n
