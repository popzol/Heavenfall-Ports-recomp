// Host test of pc_builder_tools.h: which tools the builder uses on Windows (Python and Zig, the compiler named in MH4U_ZIG)
// and under Wine or Proton (Python and llvm-mingw, named in MH4U_CLANG), how Wine is told (a test build: MH4U_BUILDER_WINE; the
// real answer is ntdll's wine_get_version), the downloads' checks, and what each tool keeps of its archive (B490). Plain
// C++20, Windows only. Build and run: app_native/pc/tests/run_tests.sh.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../pc_builder_tools.h"

using namespace pcbt;

static int failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
            ++failures;                                                   \
        }                                                                 \
    } while (0)

static bool ends_with(const char* s, const char* tail) {
    size_t a = strlen(s), b = strlen(tail);
    return a >= b && !strcmp(s + a - b, tail);
}
static bool is_sha256(const char* s) {
    if (strlen(s) != 64) return false;
    for (; *s; s++)
        if (!strchr("0123456789abcdef", *s)) return false;
    return true;
}

int main() {
    // the tool set: Windows keeps Zig and its program, Wine swaps it for llvm-mingw's target-named clang
    const ToolSet& win = tool_set(false);
    CHECK(win.tools[0] == &PYTHON && win.tools[1] == &ZIG);
    CHECK(!strcmp(win.compiler_var, "MH4U_ZIG") && !strcmp(win.compiler_path, "zig\\zig.exe"));
    const ToolSet& wine = tool_set(true);
    CHECK(wine.tools[0] == &PYTHON && wine.tools[1] == &LLVM);
    CHECK(!strcmp(wine.compiler_var, "MH4U_CLANG"));
    CHECK(!strncmp(wine.compiler_path, "llvm-mingw\\", 11) && ends_with(wine.compiler_path, "\\x86_64-w64-mingw32-clang.exe"));
    // (the folder the tool unpacks to is its name: the path begins with it)
    CHECK(!strncmp(win.compiler_path, win.tools[1]->name, strlen(win.tools[1]->name)));
    CHECK(!strncmp(wine.compiler_path, wine.tools[1]->name, strlen(wine.tools[1]->name)));

    // how Wine is told: the test hook says, else ntdll does (real Windows has no wine_get_version)
    _putenv("MH4U_BUILDER_WINE=1");
    CHECK(on_wine());
    _putenv("MH4U_BUILDER_WINE=0");
    CHECK(!on_wine());
    _putenv("MH4U_BUILDER_WINE=");
    CHECK(on_wine() == (GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr));

    // the downloads: a SHA-256 and a size each, an https source; llvm-mingw's are the release's own
    for (const Tool* t : {&PYTHON, &ZIG, &ZIG_ORG, &LLVM}) {
        CHECK(is_sha256(t->sha256));
        CHECK(!strncmp(t->url, "https://", 8) && t->size > 0 && t->unpacked > 0);
    }
    CHECK(!strcmp(LLVM.sha256, "f4f3ad8616c4183ce7b0d72df634400945b41ea9816145fc2430df6003455db7"));
    CHECK(LLVM.size == 149273202 && LLVM.prefix && ends_with(LLVM.prefix, "/") && !strcmp(LLVM.from, "GitHub"));
    CHECK(strstr(LLVM.url, "/20241217/llvm-mingw-20241217-ucrt-x86_64.zip") != nullptr);
    CHECK(!strcmp(LLVM.name, "llvm-mingw") && !strcmp(LLVM.version, "20241217"));

    // what a tool keeps: llvm-mingw's x86_64 compiler, linker and C libraries, not other targets or other programs
    CHECK(keeps(&LLVM, "bin/x86_64-w64-mingw32-clang.exe") && keeps(&LLVM, "bin/clang-19.exe") && keeps(&LLVM, "bin/ld.lld.exe"));
    CHECK(keeps(&LLVM, "bin/libclang-cpp.dll") && keeps(&LLVM, "bin/libLLVM-19.dll"));
    CHECK(keeps(&LLVM, "include/windows.h") && keeps(&LLVM, "x86_64-w64-mingw32/lib/libucrt.a"));
    CHECK(keeps(&LLVM, "lib/clang/19/include/stddef.h") && keeps(&LLVM, "lib/clang/19/lib/windows/libclang_rt.builtins-x86_64.a"));
    CHECK(!keeps(&LLVM, "bin/aarch64-w64-mingw32-clang.exe") && !keeps(&LLVM, "aarch64-w64-mingw32/lib/libucrt.a"));
    CHECK(!keeps(&LLVM, "bin/clang-tidy.exe") && !keeps(&LLVM, "python/bin/libpython3.12.dll"));
    CHECK(!keeps(&LLVM, "lib/clang/19/lib/windows/libclang_rt.builtins-aarch64.a"));
    CHECK(keeps(&ZIG, "zig.exe") && keeps(&ZIG, "lib/std/std.zig") && keeps(&ZIG_ORG, "lib/libc/mingw/crt/crt0_c.c"));
    CHECK(!keeps(&ZIG, "lib/libc/glibc/x.c") && !keeps(&ZIG_ORG, "doc/langref.html"));
    CHECK(keeps(&PYTHON, "python.exe") && keeps(&PYTHON, "anything/at/all"));  // (no list: all of it)

    std::printf("pc_builder_tools_test: %s\n", failures ? "FAILED" : "all passed");
    return failures;
}
