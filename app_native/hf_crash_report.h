// Heavenfall (1.1.2): the app's own part of the report the game writes to the log when it stops (crash_screen.cpp adds
// it with mh4n/memory.h AddReportPart, so a bad guest access's report and a crash of the app's own both end with it):
//   *** MH4U: the app at the stop, 0:12:34 into the session:
//       the game: <where it was> (Port::Hooks::FactsAtStop: the place, the menu, the weapon, the quest's number...)
//       memory: the process's resident, peak, virtual and swapped memory, its threads and map entries; the phone's
//       frames shown: <n>
//       mh4u-app.ini / mh4u.ini: the options in use, read at the stop (names, passwords and keys hidden, addresses masked)
// Everything is read at the stop and only then (open/read of /proc and the two files, fixed buffers, write through the
// report's writer): async-signal-safe, nothing kept for it while the game runs.
#pragma once

#include <cstddef>

// The two options files, once android_main.cpp knows them (copied into fixed buffers here, never at the stop).
void hf_crash_report_files(const char* app_ini, const char* game_ini);

// The part (mh4n::fault::ReportPart; `user` unused).
void hf_crash_report_app(void* user, void (*write)(const char* text, std::size_t n));
