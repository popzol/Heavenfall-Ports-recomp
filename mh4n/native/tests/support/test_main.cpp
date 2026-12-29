// The main of the test binaries that do not define MH4N_TEST_OWN_MAIN.
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iostream>

#include <doctest/doctest.h>

#ifdef _WIN32
#include <string_view>
#include <windows.h>
#endif

int main(int argc, char** argv) {
    // An assertion that fails where it cannot unwind (a worker thread, a destructor) ends the test in
    // std::terminate. Flush what doctest printed first, so that the failing assertion reaches a CI log
    // (a piped stdout is buffered and is otherwise lost on abort).
    std::set_terminate([] {
        std::cout.flush();
        std::fflush(nullptr);
        std::abort();
    });
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    // Repeated short-lived Vulkan devices in parallel processes can crash an NVIDIA
    // worker even in a capability query with no shaders. Also covers direct runs outside CTest.
    const std::string_view path(argv[0]);
    const auto name = path.substr(path.find_last_of("/\\") + 1);
    HANDLE lock = nullptr;
    if (name.starts_with("gpu_") || name.starts_with("rhi_")) {
        lock = CreateMutexW(nullptr, FALSE, L"Local\\MH4N_VulkanTests");
        if (!lock || WaitForSingleObject(lock, INFINITE) == WAIT_FAILED) {
            std::fprintf(stderr, "cannot acquire the Vulkan test mutex (%lu)\n", GetLastError());
            return 1;
        }
    }
#endif
    const int result = doctest::Context(argc, argv).run();
#ifdef _WIN32
    if (lock) {
        ReleaseMutex(lock);
        CloseHandle(lock);
    }
#endif
    return result;
}
