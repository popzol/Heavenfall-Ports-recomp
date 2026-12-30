// What auto_save.h takes from SDL, for pc_home_test (built without SDL).
#pragma once
enum SDL_ThreadPriority { SDL_THREAD_PRIORITY_LOW };
inline bool SDL_SetCurrentThreadPriority(SDL_ThreadPriority) { return true; }
