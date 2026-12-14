// Bad guest accesses (N1-02): the report, the table of reservations and the guest thread context.
//
// Everything reachable from HandleFault is async-signal-safe: loads from fixed arrays and
// thread-local PODs with constant initialisation, write(2), the host's FatalHook (which must be
// async-signal-safe too) and _exit. No fmt, no allocation, no locks, no stdio.
#include <atomic>

#if defined(_WIN32)
#include <io.h>
#include <process.h>
// BEGIN heavenfall (1.1.2): the safe read (ReadProcessMemory), the thread's id and the waits
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// END heavenfall
#else
#include <unistd.h>
// BEGIN heavenfall (B370): the safe read's pipe
#include <fcntl.h>
// END heavenfall
// BEGIN heavenfall (1.1.2): the thread's id and the waits
#include <time.h>
#if defined(__linux__)
#include <sys/syscall.h>
#elif defined(__APPLE__)
#include <pthread.h>
#endif
// END heavenfall
#endif
// BEGIN heavenfall (1.1.2): the safe read's pipe, made once (never in a handler)
#include <mutex>
// END heavenfall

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

// The guest thread a host thread switched into last, of any host thread (fix1208, the log of a game that stood still: a
// Moto G9's minute at 0 frames with the game's thread at 99 %). Read only by mh4n_guest_last_call, from another thread,
// for the log; its RCtx's LR is that of the last call boundary, so a loop that calls nothing shows its last call.
std::atomic<const u32*> g_last_regs{nullptr};
std::atomic<u32> g_last_thread{0};

void SetFaultContext(const void* rctx, u32 thread_id) {
    t_context = {static_cast<const u32*>(rctx), thread_id};
    g_last_regs.store(static_cast<const u32*>(rctx), std::memory_order_relaxed);
    g_last_thread.store(thread_id, std::memory_order_relaxed);
}

void ForgetFaultContext(const void* rctx) {
    const u32* expected = static_cast<const u32*>(rctx);
    g_last_regs.compare_exchange_strong(expected, nullptr);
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

// BEGIN heavenfall (1.1.2): the safe read's pipe, before any fault can be reported
void EnsureProbe();
// END heavenfall

} // namespace

bool RegisterReservation(std::uintptr_t base, std::size_t size) {
    EnsureProbe();  // (heavenfall, 1.1.2)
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

// BEGIN heavenfall (B370): the guest's registers and where the fault was in the game's terms (hf_fault_where.h);
// (1.1.2) the native registers, the memory around the access, the report's parts, one report at a time
namespace {

std::atomic<const fault_where::Entry*> g_code_entries{nullptr};
std::atomic<std::size_t> g_code_count{0};
std::atomic<std::uintptr_t> g_code_lo{0}, g_code_hi{0};
#if !defined(_WIN32)
int g_probe[2] = {-1, -1};  // a pipe: a safe read of memory that may not be mapped (write(2) answers EFAULT)
#endif

// The report's parts (AddReportPart), in the order they were added.
constexpr std::size_t kMaxParts = 8;
struct PartSlot {
    std::atomic<bool> taken{false};
    std::atomic<ReportPart> part{nullptr};
    std::atomic<void*> user{nullptr};
};
PartSlot g_parts[kMaxParts];

// The thread that reports a stop (its id + 1; 0: none yet), and the host threads that run guest code
// (NoteGuestHostThread).
std::atomic<std::uint64_t> g_reporter{0};
constexpr std::size_t kMaxGuestHosts = 8;
std::atomic<std::uint64_t> g_guest_hosts[kMaxGuestHosts];

void Write(const char* text, std::size_t n) {
#if defined(_WIN32)
    (void)!_write(2, text, static_cast<unsigned>(n));
#else
    (void)!write(2, text, n);
#endif
}

void EnsureProbe() {
#if !defined(_WIN32)
    static std::once_flag once;
    std::call_once(once, [] {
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
            g_probe[1] = fds[1];
            g_probe[0] = fds[0];
        }
    });
#endif
}

// The calling thread's id (the kernel's on Linux and Android: a syscall, async-signal-safe).
std::uint64_t ThisThreadId() {
#if defined(_WIN32)
    return GetCurrentThreadId();
#elif defined(__linux__)
    return static_cast<std::uint64_t>(syscall(SYS_gettid));
#elif defined(__APPLE__)
    std::uint64_t id = 0;
    pthread_threadid_np(nullptr, &id);
    return id;
#else
    return 1;
#endif
}

// The two 64-bit words at `at`, or false when they cannot be read (no signal: the copy goes through the pipe).
bool SafeRead(std::uintptr_t at, std::uint64_t* two) {
    return SafeCopy(at, two, 16);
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

// The native registers of the frame, where the platform gave them.
void ReportNative(const FaultFrame& frame) {
    if (frame.nregs <= 0) return;
#if defined(__aarch64__) || defined(_M_ARM64)
    static const char* const kNames[31] = {"x0",  "x1",  "x2",  "x3",  "x4",  "x5",  "x6",  "x7",  "x8",  "x9",  "x10",
                                           "x11", "x12", "x13", "x14", "x15", "x16", "x17", "x18", "x19", "x20", "x21",
                                           "x22", "x23", "x24", "x25", "x26", "x27", "x28", "x29", "x30"};
    constexpr int kCount = 31;
#else
    static const char* const kNames[16] = {"rax", "rbx", "rcx", "rdx", "rsi", "rdi", "rbp", "rsp",
                                           "r8",  "r9",  "r10", "r11", "r12", "r13", "r14", "r15"};
    constexpr int kCount = 16;
#endif
    char line[1024];
    const int n = frame.nregs < kCount ? frame.nregs : kCount;
    Write(line, fault_where::FormatNativeRegisters(line, sizeof line, kNames, frame.regs, n, frame.sp, frame.pc));
}

// The memory around `at`, 64 bytes each way, as lines of 16. `lo`, `hi`: what may be read (the guest's memory, or the
// whole of the host's); `label_base`, `digits`: the labels (the guest's addresses, or the host's).
void ReportMemory(const char* title, std::uintptr_t at, std::uintptr_t lo, std::uintptr_t hi, std::uintptr_t label_base,
                  int digits) {
    Write(title, std::char_traits<char>::length(title));
    fault_where::DumpAround(
        at, lo, hi, label_base, digits, 64, 64, "(outside the guest's memory)",
        [](std::uintptr_t address, std::uint8_t* out) { return SafeCopy(address, out, fault_where::kLineBytes); },
        [](const char* text, std::size_t n) { Write(text, n); });
}

}  // namespace

bool SafeCopy(std::uintptr_t at, void* out, std::size_t n) {
#if defined(_WIN32)
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(at), out, n, &got) != 0 && got == n;
#else
    if (g_probe[0] < 0) return false;
    auto* to = static_cast<char*>(out);
    while (n > 0) {
        const std::size_t piece = n < 256 ? n : 256;
        const ssize_t wrote = write(g_probe[1], reinterpret_cast<const void*>(at), piece);
        if (wrote != static_cast<ssize_t>(piece)) {
            char sink[256];
            if (wrote > 0) (void)!read(g_probe[0], sink, static_cast<std::size_t>(wrote));  // (a part copied: drained)
            return false;
        }
        if (read(g_probe[0], to, piece) != static_cast<ssize_t>(piece)) return false;
        at += piece;
        to += piece;
        n -= piece;
    }
    return true;
#endif
}

bool ReadGuest(u32 address, void* out, std::size_t n) {
    for (const Slot& slot : g_slots) {
        const std::uintptr_t base = slot.base.load();
        if (base != 0) {
            return n <= kAddressSpaceSize - address && SafeCopy(base + address, out, n);
        }
    }
    return false;
}

bool AddReportPart(ReportPart part, void* user) {
    for (PartSlot& slot : g_parts) {
        if (!slot.taken.exchange(true)) {
            slot.user.store(user);
            slot.part.store(part, std::memory_order_release);
            return true;
        }
    }
    return false;
}

void RemoveReportPart(ReportPart part, void* user) {
    for (PartSlot& slot : g_parts) {
        if (slot.part.load() == part && slot.user.load() == user) {
            slot.part.store(nullptr);
            slot.user.store(nullptr);
            slot.taken.store(false);
            return;
        }
    }
}

void WriteReportParts(ReportWrite write) {
    const ReportWrite to = write != nullptr ? write : Write;
    for (PartSlot& slot : g_parts) {
        if (const ReportPart part = slot.part.load(std::memory_order_acquire)) {
            part(slot.user.load(), to);
        }
    }
}

bool ClaimReport(bool* same) {
    const std::uint64_t me = ThisThreadId() + 1;
    std::uint64_t expected = 0;
    const bool first = g_reporter.compare_exchange_strong(expected, me);
    if (same != nullptr) *same = !first && expected == me;
    return first;
}

void WaitForReportEnd(int seconds) {
    for (int i = 0; i < seconds * 10; ++i) {
#if defined(_WIN32)
        Sleep(100);
#else
        const timespec step{0, 100 * 1000 * 1000};
        nanosleep(&step, nullptr);
#endif
    }
}

void NoteGuestHostThread() {
    // (an emulated thread-local, Android's below API 29, is made at its first use: here, never in a handler)
    const void* volatile touched = &t_context;
    (void)touched;
    const std::uint64_t me = ThisThreadId() + 1;
    for (const auto& slot : g_guest_hosts) {
        if (slot.load() == me) return;
    }
    for (auto& slot : g_guest_hosts) {
        std::uint64_t empty = 0;
        if (slot.compare_exchange_strong(empty, me)) return;
    }
}

bool RunsGuestCode() {
    const std::uint64_t me = ThisThreadId() + 1;
    for (const auto& slot : g_guest_hosts) {
        if (slot.load() == me) return true;
    }
    return false;
}

void ReportHostStop(const FaultFrame& frame, bool has_address, std::uintptr_t address, const char* what) {
    ReportNative(frame);
    if (RunsGuestCode()) {
        const FaultContext ctx = t_context;  // (made when the thread was noted)
        char line[160];
        fault_where::Text t(line, sizeof line);
        t.Str("mh4n: this host thread runs the game's code: ");
        if (ctx.regs != nullptr) {
            t.Str("guest thread ");
            t.Dec(ctx.thread_id);
        } else {
            t.Str("no guest thread on it at the stop");
        }
        t.Str("\n");
        Write(line, t.size());
        ReportWhere(frame, ctx);
    }
    if (has_address) {
        char title[160];
        fault_where::Text t(title, sizeof title - 1);
        t.Str("mh4n: the memory around ");
        t.Str(what);
        t.Str(" ");
        t.Hex(address, 16);
        t.Str(", 16 bytes a line (> its line):\n");
        title[t.size()] = '\0';
        ReportMemory(title, address, 0, ~static_cast<std::uintptr_t>(0), 0, 16);
    }
}
// END heavenfall

bool HandleFault(std::uintptr_t host_addr, FaultAccess access, const FaultFrame& frame) {
    for (const Slot& slot : g_slots) {
        const std::uintptr_t base = slot.base.load();
        if (base == 0 || host_addr < base || host_addr >= slot.end.load()) {
            continue;
        }
        // BEGIN heavenfall (1.1.2): one report at a time; a second thread's stop waits for the first to end the process
        bool same = false;
        if (!ClaimReport(&same)) {
            if (!same) WaitForReportEnd(10);
            _exit(3);
        }
        // END heavenfall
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
        // BEGIN heavenfall (1.1.2): the native registers, the guest's memory around the access, the report's parts
        ReportNative(frame);
        {
            char title[160];
            fault_where::Text t(title, sizeof title - 1);
            t.Str("mh4n: the guest's memory around ");
            t.Hex(guest_addr, 8);
            t.Str(", 16 bytes a line (> the line of the access):\n");
            title[t.size()] = '\0';
            ReportMemory(title, host_addr, base, slot.end.load(), base, 8);
        }
        WriteReportParts();
        // END heavenfall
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
    if (map.count != 0) fault::EnsureProbe();
}

}  // namespace mh4n
// END heavenfall

// (the app's minute line when no frame came: where the game's guest thread is, its LR at the last call boundary)
extern "C" int mh4n_guest_last_call(unsigned* lr, unsigned* thread_id) {
    const mh4n::u32* regs = mh4n::g_last_regs.load(std::memory_order_relaxed);
    if (regs == nullptr) return 0;
    *lr = static_cast<const volatile mh4n::u32*>(regs)[14];
    *thread_id = mh4n::g_last_thread.load(std::memory_order_relaxed);
    return 1;
}
