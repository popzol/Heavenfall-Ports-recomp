// The error screen when the game crashes, as the MHGU port's (its platform/android.c: fault_handler, the report,
// plat_fatal_notice, LogShareActivity): the screen that tells the player the game stopped and offers to share the log
// comes up instead of the app vanishing.
//   - a bad guest memory access: the runtime writes its report to the log and calls the FatalHook installed here
//     before it ends the process (mh4n/memory.h SetFatalHook);
//   - a crash of the host's own (SIGSEGV or SIGBUS outside the guest's memory, SIGABRT, SIGILL, SIGFPE, SIGTRAP): the
//     handlers here write the signal, the address, the thread and a backtrace to the log first.
// Either way the crashing thread only writes a byte to a pipe and waits (both async-signal-safe): a thread of the app's,
// attached to Java beforehand, opens the screen (GameActivity.crashReport: LogShareActivity in its own process, which
// outlives this one), and the process then ends. If that thread can't (Java itself stuck), the process ends after a few
// seconds anyway, as before.
// The game's own end with an error (Runtime::Boot failing) opens the same screen from android_main.cpp.
// A lost GPU device (the renderer's driver hook, gpu_driver.cpp) opens it too, as MHGU for Android's FATAL on a lost
// device does: before, the game froze on its last picture with 0 FPS until it was closed by hand (4u-native #47).
// BEGIN heavenfall (1.1.2): the report at a stop says everything it can, and is written only then (no tracing during
// play, no buffers kept for it). It goes to log.txt (stderr; Share log sends it, and the error screen adds the system
// log's errors after it):
//   - a bad guest memory access (mh4n fault.cpp): the address and the access; the guest registers as last stored;
//     where it happened in the game's terms (the guest function at the native pc and its callers up the frame chain,
//     or the app's own code: hf_fault_where.h); the native registers (the recompiled code keeps the guest's live
//     registers there); the guest's memory 64 bytes each way of the access, 16 a line, spans that can't be read said
//     so (a safe read through a pipe: no second fault);
//   - a crash of the host's own (OnSignal): the signal, its code, the address, the thread's name, pc and lr; the native
//     registers; on the thread that runs the game's code, its guest thread's registers and where it stopped in the
//     game's terms (who called into the app's code); the memory around the fault's address (a bad access) or the pc
//     (a bad instruction, a trap); the native backtrace;
//   - then, for both and for a lost GPU device, the report's parts (mh4n/memory.h AddReportPart): every guest thread
//     the scheduler holds (id, name, state, priority, processor, its stored pc, lr and sp) and the app's own state
//     (hf_crash_report.h: where the game was, the quest's number, the process's and the phone's memory, the frames
//     shown, the options in use with names and passwords hidden). The log's lines before the report are the session's
//     last ones: nothing of the log is held in memory to add.
//   - a Java exception (com.mh4u.port.Diag): its stack, the memory and every other thread's stack, to java_crash.txt
//     (Share log takes it), and a line naming it in log.txt.
// One report at a time (mh4n::fault::ClaimReport): a second thread that stops meanwhile waits for the first to end
// the process.
// END heavenfall
#pragma once

// android_main.cpp, before the game starts, on the thread SDL gave a JNIEnv (it finds GameActivity there).
void crash_screen_install();

// The GPU's device is lost (mh4n rhi DriverHooks::device_lost, on whichever thread saw it): the line in the log, the
// error screen, and the process ends. `where`: what said so (a submission, a fence, a wait) and after which submission.
void crash_screen_device_lost(const char* where);
