#pragma once

#include <utility>

namespace pc_screens {

// Only choose optimal up front when GL explicitly rules out linear RGBA8.
struct ImportTiling {
    bool optimal = false;
    unsigned stale = 0;

    void Configure(bool linear_supported, bool optimal_supported) {
        optimal = optimal_supported && !linear_supported;
        stale = 0;
    }
    // Linear pictures already in flight when the renderer switched pools.
    bool Skip(bool linear) const { return linear && optimal; }
};

// Called after the first Ready() returned false. Poll a full queue before evicting
// anything. An existing entry can become ready during the poll and leave the queue.
template<class View, class Picture, class Region, class Poll>
bool QueueAndPoll(View& view, const Picture& picture, const Region& region, Poll poll) {
    for (int i = 0; i < view.pending_count; ++i)
        if (view.pending[i] == picture) return poll(view);
    const bool full = view.pending_count == View::kPendingMax;
    const bool shown = full && poll(view);
    if (view.pending_count == View::kPendingMax) {  // (the oldest is the next one done: the second goes)
        for (int i = 2; i < view.pending_count; ++i) {
            view.pending[i - 1] = std::move(view.pending[i]);
            view.pending_region[i - 1] = view.pending_region[i];
        }
        --view.pending_count;
        view.pending[view.pending_count].reset();
    }
    const int i = view.pending_count++;
    view.pending[i] = picture;
    view.pending_region[i] = region;
    return full ? shown : poll(view);
}

}  // namespace pc_screens
