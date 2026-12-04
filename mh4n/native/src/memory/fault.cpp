// Bad guest accesses (N1-02): the report, the table of reservations and the guest thread context.
//
// Everything reachable from HandleFault is async-signal-safe: loads from fixed arrays and
// thread-local PODs with constant initialisation, write(2), the host's FatalHook (which must be
// async-signal-safe too) and _exit. No fmt, no allocation, no locks, no stdio.
#include <atomic>

#if defined(_WIN32)
#include <io.h>
#include <process.h>
#else
#include <unistd.h>
// BEGIN heavenfall (B370): the safe read's pipe
#include <fcntl.h>
// END heavenfall
#endif

#include "host.h"

namespace mh4n {
namespace {

struct FaultContext {
    const u32* regs; // an RCtx; r[14] is the LR
    u32 thread_id;
};
thread_local FaultContext t_context = {nullptr, 0};
std::atomic<FatalHook> g_fatal_hook{nullptr};

class Writer {
public:
    Writer(char* out, std::size_t capacity) : out_(out), capacity_(capacity) {}
    void Str(const char* s) {
        while (*s != '\0') {
            Put(*s++);
        }
    }
    void Hex32(u32 value) {
        Str("0x");
        for (int shift = 28; shift >= 0; shift -= 4) {
            Put("0123456789abcdef"[(value >> shift) & 0xF]);
        }
    }
    void Dec(u32 value) {
        char digits[10];
        int n = 0;
        do {
            digits[n++] = static_cast<char>('0' + value % 10);
            value /= 10;
        } while (value != 0);
        while (n > 0) {
            Put(digits[--n]);
        }
    }
    std::size_t size() const { return size_; }

private:
    void Put(char c) {
        if (size_ < capacity_) {
            out_[size_] = c;
        }
        ++size_;
    }
    char* out_;
    std::size_t capacity_;
    std::size_t size_ = 0;
};

} // namespace

void SetFaultContext(const void* rctx, u32 thread_id) {
    t_context = {static_cast<const u32*>(rctx), thread_id};
}

void ClearFaultContext() {
    t_context = {nullptr, 0};
}

void SetFatalHook(FatalHook hook) {
    g_fatal_hook.store(hook);
}

std::size_t FormatFaultReport(char* out, std::size_t capacity, u32 guest_addr, FaultAccess access,
                              bool has_context, u32 thread_id, u32 lr) {
    Writer w(out, capacity);
    w.Str("mh4n: bad guest memory access: ");
    w.Str(access == FaultAccess::Read ? "read" : access == FaultAccess::Write ? "write" : "access");
    w.Str(" at ");
    w.Hex32(guest_addr);
    if (has_context) {
        w.Str(" (guest thread ");
        w.Dec(thread_id);
        w.Str(", lr ");
        w.Hex32(lr);
        w.Str(")\n");
    } else {
        w.Str(" (no guest thread)\n");
    }
    return w.size() < capacity ? w.size() : capacity;
}

} // namespace mh4n

namespace mh4n::fault {
namespace {

constexpr std::size_t kMaxReservations = 16;
struct Slot {
    std::atomic<std::uintptr_t> base{0};
    std::atomic<std::uintptr_t> end{0};
};
Slot g_slots[kMaxReservations];

} // namespace

bool RegisterReservation(std::uintptr_t base, std::size_t size) {
    for (Slot& slot : g_slots) {
        std::uintptr_t expected = 0;
        // a slot whose end is still 0 matches nothing
        if (slot.base.compare_exchange_strong(expected, base)) {
            slot.end.store(base + size);
            return true;
        }
    }
    return false;
}

void UnregisterReservation(std::uintptr_t base) {
    for (Slot& slot : g_slots) {
        if (slot.base.load() == base) {
            slot.end.store(0);
            slot.base.store(0);
            return;
        }
    }
}

// BEGIN heavenfall (B370): the form without a frame (the report's first line and the registers only)
bool HandleFault(std::uintptr_t host_addr, FaultAccess access) {
    return HandleFault(host_addr, access, FaultFrame{});
}
// END heavenfall

// BEGIN heavenfall (B370): the guest's registers and where the fault was in the game's terms (hf_fault_where.h)
namespace {

std::atomic<const fault_where::Entry*> g_code_entries{nullptr};
std::atomic<std::size_t> g_code_count{0};
std::atomic<std::uintptr_t> g_code_lo{0}, g_code_hi{0};
#if !defined(_WIN32)
int g_probe[2] = {-1, -1};  // a pipe: a safe read of memory that may not be mapped (write(2) answers EFAULT)
#endif

void Write(const char* text, std::size_t n) {
#if defined(_WIN32)
    (void)!_write(2, text, static_cast<unsigned>(n));
#else
    (void)!write(2, text, n);
#endif
}

// The two 64-bit words at `at`, or false when they cannot be read (no signal: the copy goes through the pipe).
bool SafeRead(std::uintptr_t at, std::uint64_t* two) {
#if defined(_WIN32)
    (void)at;
    (void)two;
    return false;  // (the Windows handler gives no frame chain)
#else
    if (g_probe[0] < 0) return false;
    const ssize_t wrote = write(g_probe[1], reinterpret_cast<const void*>(at), 16);
    if (wrote != 16) {
        char sink[16];
        if (wrote > 0) (void)!read(g_probe[0], sink, static_cast<std::size_t>(wrote));  // (a part copied: drained)
        return false;
    }
    return read(g_probe[0], two, 16) == 16;
#endif
}

void ReportWhere(const FaultFrame& frame, const FaultContext& ctx) {
    char line[1024];
    if (ctx.regs != nullptr) {
        Write(line, fault_where::FormatRegisters(line, sizeof line, ctx.regs));
    }
    if (frame.pc == 0) return;
    fault_where::Map map;
    map.count = g_code_count.load();
    map.entries = map.count != 0 ? g_code_entries.load() : nullptr;
    map.lo = g_code_lo.load();
    map.hi = g_code_hi.load();
    constexpr std::size_t kFrames = 16;
    std::uintptr_t returns[kFrames];
    std::size_t n = 0;
    // A leaf function keeps its caller in the link register only; a function that calls keeps there the return
    // address of its last call, inside itself: left out then.
    if (frame.lr != 0 && fault_where::Find(map, frame.lr) != fault_where::Find(map, frame.pc)) {
        returns[n++] = frame.lr;
    }
    n += fault_where::WalkFrames(frame.fp, frame.sp, SafeRead, returns + n, kFrames - n);
    Write(line, fault_where::FormatWhere(line, sizeof line, map, frame.pc, returns, n));
}

}  // namespace
// END heavenfall

bool HandleFault(std::uintptr_t host_addr, FaultAccess access, const FaultFrame& frame) {
    for (const Slot& slot : g_slots) {
        const std::uintptr_t base = slot.base.load();
        if (base == 0 || host_addr < base || host_addr >= slot.end.load()) {
            continue;
        }
        // A fault in the guard after the 4 GiB is reported as the address it would have been
        // (wrapped to 32 bits).
        const u32 guest_addr = static_cast<u32>(host_addr - base);
        char line[160];
        const FaultContext& ctx = t_context;
        const std::size_t n =
            FormatFaultReport(line, sizeof line, guest_addr, access, ctx.regs != nullptr,
                              ctx.thread_id, ctx.regs != nullptr ? ctx.regs[14] : 0);
        Write(line, n);
        ReportWhere(frame, ctx);  // (heavenfall, B370)
        if (const FatalHook hook = g_fatal_hook.load()) {
            hook();  // (the host's error screen, before the process is gone)
        }
        _exit(3);
    }
    return false;
}

} // namespace mh4n::fault

// BEGIN heavenfall (B370): the code library's functions for the report (hf_fault_where.h)
namespace mh4n {

void SetFaultCodeMap(const fault_where::Map& map) {
    fault::g_code_count.store(0);  // (a handler that runs meanwhile sees no map rather than half of one)
    fault::g_code_entries.store(map.entries);
    fault::g_code_lo.store(map.lo);
    fault::g_code_hi.store(map.hi);
    fault::g_code_count.store(map.entries != nullptr ? map.count : 0);
#if !defined(_WIN32)
    if (fault::g_probe[0] < 0 && map.count != 0) {
        int fds[2];
#if defined(__linux__)
        const bool made = pipe2(fds, O_CLOEXEC) == 0;
#else
        const bool made = pipe(fds) == 0;
        if (made) {
            fcntl(fds[0], F_SETFD, FD_CLOEXEC);
            fcntl(fds[1], F_SETFD, FD_CLOEXEC);
        }
#endif
        if (made) {
            fault::g_probe[1] = fds[1];
            fault::g_probe[0] = fds[0];
        }
    }
#endif
}

}  // namespace mh4n
// END heavenfall
