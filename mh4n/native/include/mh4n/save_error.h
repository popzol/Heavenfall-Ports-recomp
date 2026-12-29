#pragma once

namespace mh4n {
// Set once by the window before the game starts. MH4U ignores the
// return value of its final stream close, so also warn outside the game.
inline void (*save_error_notice)() = nullptr;
inline void ReportSaveError() {
    if (save_error_notice) save_error_notice();
}
}  // namespace mh4n
