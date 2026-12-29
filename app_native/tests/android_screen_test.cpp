// Android presentation and direct touch, without SDL or a device.
#include "../android_screen.h"

struct Picture {
    bool ready = false;
    bool Ready() const { return ready; }
    bool WaitReady(unsigned long long ns) const { return ns == 100'000'000 && ready; }
};

int main() {
    using namespace android_screen;
    int failures = 0;
    failures += !CanShow(Fence::Queued, Picture{false});
    failures += CanShow(Fence::ImportFailed, Picture{false});
    failures += CanShow(Fence::WaitFailed, Picture{false});
    failures += !CanShow(Fence::ImportFailed, Picture{true});
    failures += !CanShow(Fence::WaitFailed, Picture{true});

    for (int source = 0; source < 3; ++source) {
        bool touching = true, items = source == 1, second = source == 2;
        int releases = 0;
        auto up = [&] { ++releases; };
        CancelTouch(touching, items, second, up);  // WILL_ENTER_BACKGROUND
        CancelTouch(touching, items, second, up);  // DID_ENTER_BACKGROUND
        failures += touching || items || second || releases != 1;
    }
    return failures;
}
