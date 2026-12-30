#pragma once
#include <SDL3/SDL.h>
#include "../heavenfall/save_snapshots.h"
#include "mh4n/save_activity.h"
#include <thread>
#include <condition_variable>
#include <memory>

namespace saves {
// Seed before the first write. Suspend and quit only wake the worker.
struct Worker {
    std::condition_variable wake;
    std::atomic<bool> early{}, stop{};
    void Request(bool ending = false) { if (ending) stop = true; early = true; wake.notify_one(); }
    void Run(Store store) {
        using namespace mh4n::save_activity;
        SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
        unsigned long long saved = 0, last = 0;
        int quiet = 0;
        std::mutex mutex;
        std::unique_lock lock(mutex);
        do {
            wake.wait_for(lock,std::chrono::milliseconds(250),[&]{ return early.load(); });
            auto n = writes.load();
            quiet = n == last ? quiet+1 : 0;
            last = n;
            if ((!early.exchange(false) && quiet < 8) || n == saved || writers) continue;
            quiet = 0;
            saved = n;  // (a copy that fails waits for the next change in the save)
            try {
                if (saved_system && std::filesystem::exists(store.Note())) store.Done();
                saved_system = false;
                store.Take([&]{return !writers && n == writes;});
            } catch (...) { std::fprintf(stderr,"[save] Automatic backup unavailable or save changed. Waiting for the next change.\n"); }
        } while (!stop);
    }
};
struct AutoSave {
    std::shared_ptr<Worker> worker = std::make_shared<Worker>();
    AutoSave(const Text& root, const Text& backup) {
        Store store(PathOf(root),PathOf(backup),{});
        store.Seed();
        try { std::thread([w=worker,store]{w->Run(store);}).detach(); }
        catch (...) { std::fprintf(stderr,"[save] Cannot start automatic backups\n"); }
    }
    ~AutoSave() { worker->Request(true); }
};
}
