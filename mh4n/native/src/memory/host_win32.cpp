// The Windows side of the guest memory (N1-02): VirtualAlloc for the reservation and a vectored
// exception handler for the bad accesses. Built and tested by the native-windows job of
// .github/workflows/native.yml (N1-22), and cross-built and run under wine when working without a runner.
#if defined(_WIN32)

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "host.h"

namespace mh4n::host {
namespace {

LONG CALLBACK Handler(PEXCEPTION_POINTERS info) {
    const EXCEPTION_RECORD* record = info->ExceptionRecord;
    if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2) {
        // ExceptionInformation[0]: 0 read, 1 write, 8 execute; [1]: the address
        const ULONG_PTR kind = record->ExceptionInformation[0];
        const FaultAccess access = kind == 0   ? FaultAccess::Read
                                   : kind == 1 ? FaultAccess::Write
                                               : FaultAccess::Unknown;
        // BEGIN heavenfall (B370): the faulting pc (Windows' x64 code keeps no frame chain to walk: the pc only)
        fault::FaultFrame frame;
#if defined(_M_X64) || defined(__x86_64__)
        frame.pc = static_cast<std::uintptr_t>(info->ContextRecord->Rip);
        // (1.1.2) the general registers for the report; the frame pointer stays 0: nothing to walk
        const CONTEXT& c = *info->ContextRecord;
        const DWORD64 all[16] = {c.Rax, c.Rbx, c.Rcx, c.Rdx, c.Rsi, c.Rdi, c.Rbp, c.Rsp,
                                 c.R8,  c.R9,  c.R10, c.R11, c.R12, c.R13, c.R14, c.R15};
        for (int i = 0; i < 16; ++i) frame.regs[i] = static_cast<std::uintptr_t>(all[i]);
        frame.nregs = 16;
        frame.sp = static_cast<std::uintptr_t>(c.Rsp);
#elif defined(_M_ARM64) || defined(__aarch64__)
        frame.pc = static_cast<std::uintptr_t>(info->ContextRecord->Pc);
        frame.lr = static_cast<std::uintptr_t>(info->ContextRecord->Lr);
#endif
        // END heavenfall
        // Does not return for a fault inside a guest reservation.
        fault::HandleFault(static_cast<std::uintptr_t>(record->ExceptionInformation[1]), access, frame);
    }
    return EXCEPTION_CONTINUE_SEARCH; // anyone else's: the next handler
}

} // namespace

std::size_t PageSize() {
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    return info.dwPageSize;
}

void* Reserve(std::size_t size) {
    return VirtualAlloc(nullptr, size, MEM_RESERVE, PAGE_NOACCESS);
}

void Release(void* base, std::size_t) {
    VirtualFree(base, 0, MEM_RELEASE);
}

bool Commit(void* addr, std::size_t size) {
    return VirtualAlloc(addr, size, MEM_COMMIT, PAGE_READWRITE) != nullptr;
}

bool Decommit(void* addr, std::size_t size) {
    return VirtualFree(addr, size, MEM_DECOMMIT) != 0;
}

void InstallFaultHandler() {
    static const PVOID handle = AddVectoredExceptionHandler(1, Handler);
    (void)handle;
}

void InstallThreadFaultStack() {}

} // namespace mh4n::host

#endif // _WIN32
