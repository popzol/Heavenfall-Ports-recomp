// Host test of the PC pending queue. app_native/tests/run_tests.sh
#include <memory>

#include "../pc/pc_pending.h"

struct View {
    static constexpr int kPendingMax = 3;
    int pending_count = 3;
    std::shared_ptr<int> pending[3] = {std::make_shared<int>(1), std::make_shared<int>(2), std::make_shared<int>(3)};
    int pending_region[3] = {10, 20, 30};
};

int main() {
    pc_screens::ImportTiling tiling;
    tiling.Configure(false, false);  // query unavailable, try the renderer's choice
    if (tiling.Skip(true) || tiling.Skip(false)) return 6;
    tiling.Configure(true, true);    // keep the linear path where both are supported
    if (tiling.Skip(true)) return 7;
    tiling.Configure(false, true);   // GL advertises optimal alone
    if (!tiling.optimal || !tiling.Skip(true) || tiling.Skip(false)) return 8;
    tiling.Configure(true, true);
    tiling.optimal = true;           // runtime rejection, linear pictures still queued
    if (!tiling.Skip(true) || !tiling.Skip(true) || tiling.Skip(false)) return 9;

    // In a queue with room the new picture may finish during this pass.
    View small;
    small.pending_count = 1;
    const auto second = std::make_shared<int>(2);
    auto latest_ready = [&](View& q) {
        return q.pending_count == 2 && q.pending[1] == second && q.pending_region[1] == 20;
    };
    if (!pc_screens::QueueAndPoll(small, second, 20, latest_ready)) return 4;
    if (!pc_screens::QueueAndPoll(small, second, 20, latest_ready)) return 5;

    for (int ready = 0; ready <= 3; ++ready) {
        View v;
        const auto incoming = ready == 3 ? v.pending[2] : std::make_shared<int>(4);
        int selected = 0;
        // Simulate ShowFinishedPending. In the last case the incoming picture
        // was already queued and completed between the first check and this poll.
        const bool shown = pc_screens::QueueAndPoll(v, incoming, *incoming * 10, [&](View& q) {
            for (int i = q.pending_count - 1; i >= 0; --i) {
                if (*q.pending[i] > ready) continue;
                selected = *q.pending[i];
                q.pending_count -= i + 1;
                for (int j = 0; j < q.pending_count; ++j) {
                    q.pending[j] = std::move(q.pending[j + i + 1]);
                    q.pending_region[j] = q.pending_region[j + i + 1];
                }
                return true;
            }
            return false;
        });
        if (shown != (ready != 0) || selected != ready) return 1;
        if (v.pending_count != (ready == 3 ? 0 : ready == 2 ? 2 : 3)) return 2;
        for (int i = 0; i < v.pending_count; ++i) {
            const int expected = ready == 0 && i == 0 ? 1 : 5 - v.pending_count + i;
            if (!v.pending[i] || *v.pending[i] != expected || v.pending_region[i] != expected * 10) return 3;
        }
    }
    return 0;
}
