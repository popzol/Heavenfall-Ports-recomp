#pragma once

namespace android_screen {

enum class Fence { Queued, ImportFailed, WaitFailed };

template <typename Picture>
bool CanShow(Fence result, const Picture& picture) {
    if (result == Fence::Queued) return true;
    if (result == Fence::ImportFailed) return picture.WaitReady(100'000'000);
    return picture.Ready();
}

template <typename Release>
void CancelTouch(bool& touching, bool& items, bool& second, Release release) {
    if (!touching) return;
    touching = items = second = false;
    release();
}

}  // namespace android_screen
