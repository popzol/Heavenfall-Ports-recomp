// Heavenfall (1.1.2): the guest threads in the report at a stop. The scheduler adds its part to the report
// (mh4n/memory.h AddReportPart) while it lives: every thread it holds, by id, with its name, state, priority, processor
// and its registers as the thread last stored them, read only at the stop. Before 1.1.2 the report named one thread.
#include <doctest/doctest.h>

#if !__has_include("recomp.h")
// A copy of native/ on its own (see native/src/cpu/CMakeLists.txt) builds no code host.
TEST_CASE("hf_fault_report: the code host is not built without the repository's fibers and recomp.h") {}
#else

#include <memory>
#include <string>

#include "mh4n/clock.h"
#include "mh4n/cpu.h"
#include "mh4n/kernel.h"
#include "mh4n/memory.h"
#include "mh4n/scheduler.h"
#include "../src/cpu/recomp_c.h"  // last: it defines macros

using namespace mh4n;

namespace {

std::string g_text;

void Capture(const char* text, std::size_t n) {
    g_text.append(text, n);
}

std::string Hex8(u32 value) {
    static const char digits[] = "0123456789abcdef";
    std::string out = "0x";
    for (int shift = 28; shift >= 0; shift -= 4) out += digits[(value >> shift) & 0xF];
    return out;
}

}  // namespace

TEST_CASE("hf_fault_report: the report lists the scheduler's guest threads by id, with their registers as stored") {
    auto memory = GuestMemory::Create();
    REQUIRE(memory != nullptr);
    ManualTimeSource time;
    GameClock clock(time);
    auto host = std::make_unique<CodeHost>(*memory);
    auto kernel = std::make_unique<Kernel>(*memory, 0);
    auto sched = std::make_unique<GuestScheduler>(*kernel, *host, clock, time, nullptr);
    auto process = kernel->NewProcess("app");
    auto main = kernel->NewThread("app-main", 48, 0, process);
    auto worker = kernel->NewThread("app-0x00123456", 24, 1, process);
    auto bare = kernel->NewThread("app-never-attached", 63, 0, process);  // (the scheduler doesn't hold it)
    // (attached in the reverse order: the report sorts them by id)
    GuestThread& w = sched->Attach(worker);
    GuestThread& m = sched->AttachFunction(main, [] {});
    m.Context().r[13] = 0x0ffffe80;
    m.Context().r[14] = 0x00bfa874;
    m.Context().r[15] = 0x00100000;
    w.Context().r[13] = 0x0fff0000;
    w.Context().r[14] = 0x00bfa6c0;
    w.Context().r[15] = 0x00123456;
    sched->Start(main);
    worker->status = ThreadStatus::WaitArb;  // (as an address arbiter's wait leaves it)
    worker->wait_address = 0x08123450;

    g_text.clear();
    fault::WriteReportParts(Capture);
    CAPTURE(g_text);
    const std::string head = "mh4n: the guest threads (2), their registers as last stored:\n";
    const std::string first = "  thread " + std::to_string(main->thread_id) +
                              " \"app-main\": Ready, priority 48, processor 0, pc 0x00100000 lr 0x00bfa874 "
                              "sp 0x0ffffe80\n";
    const std::string second = "  thread " + std::to_string(worker->thread_id) + " \"app-0x00123456\": WaitArb at " +
                               Hex8(0x08123450) + ", priority 24, processor 1, pc 0x00123456 lr 0x00bfa6c0 " +
                               "sp 0x0fff0000\n";
    REQUIRE(main->thread_id < worker->thread_id);
    CHECK(g_text.find(head + first + second) != std::string::npos);
    CHECK(g_text.find("app-never-attached") == std::string::npos);

    // the order of scheduler.h's lifetime rules: the threads, the kernel, then the scheduler (which takes its part out)
    sched->Shutdown();
    main.reset();
    worker.reset();
    bare.reset();
    process.reset();
    kernel.reset();
    sched.reset();
    host.reset();
    g_text.clear();
    fault::WriteReportParts(Capture);
    CHECK(g_text.find("guest threads") == std::string::npos);
}

#endif  // __has_include("recomp.h")
