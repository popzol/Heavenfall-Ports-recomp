// MH4U for PC: the builder's tools, and which of them a run uses (pc_builder.cpp; the host test pc_builder_tools_test.cpp
// includes this file alone). On Windows the C compiler is Zig (zigcc.exe runs `zig cc`). Under Wine and Proton Zig can't run:
// it asks Windows for the path of its own program and Wine's answer makes it stop ("unable to find zig self exe path"), in
// Zig 0.13 and 0.15 alike (B490); llvm-mingw's clang, the compiler the game's library has always been built with by hand on
// Windows, doesn't ask, so there the tools are Python and llvm-mingw.
// BEGIN heavenfall
#pragma once
#include <windows.h>

#include <cstdint>
#include <cstring>

namespace pcbt {

struct Tool {
    const char *name, *version, *url, *sha256;
    int64_t size, unpacked;
    const char* prefix;           // the folder in the archive the tool is in (null: the archive's root, all of it kept)
    const char* from;             // the source, in the log and on the page
    const char* const* keep;      // what of the archive is unpacked, under its prefix: a name, or a folder (ending in /)
};

// The parts of Zig `zig cc` reads for x86_64-windows-gnu C (its MinGW-w64 and compiler-rt are built from them once),
// under the archive's prefix: the C libraries and headers of other systems, libc++ and the sanitizers stay out
inline const char* const ZIG_KEEP[] = {"zig.exe", "LICENSE", "lib/c.zig", "lib/zig.h", "lib/compiler_rt.zig", "lib/compiler_rt/",
                                       "lib/compiler/", "lib/std/", "lib/include/", "lib/libc/mingw/",
                                       "lib/libc/include/any-windows-any/", "lib/libunwind/", nullptr};
// What llvm-mingw's x86_64 C compiling and linking of a DLL reads: the target-named clang and the wrapper that runs the real
// one, with the libraries it loads, lld, ar and the configuration files; Clang's own headers and runtime; the MinGW-w64
// headers and x86_64's libraries. The other targets (i686, aarch64, armv7), LLDB, clang-tidy, clangd and Python stay out.
inline const char* const LLVM_KEEP[] = {"LICENSE.TXT", "bin/x86_64-w64-mingw32-clang.exe", "bin/clang.exe", "bin/clang-19.exe",
                                        "bin/clang-target-wrapper.exe", "bin/ld.lld.exe",
                                        "bin/llvm-ar.exe", "bin/x86_64-w64-mingw32-llvm-ar.exe", "bin/x86_64-w64-windows-gnu.cfg",
                                        "bin/mingw32-common.cfg", "bin/libclang-cpp.dll", "bin/libLLVM-19.dll",
                                        "bin/libc++.dll", "bin/libunwind.dll", "bin/libwinpthread-1.dll",
                                        "lib/clang/19/include/", "lib/clang/19/lib/windows/libclang_rt.builtins-x86_64.a",
                                        "x86_64-w64-mingw32/lib/", "include/", nullptr};

inline const Tool PYTHON = {"python", "3.14.9", "https://www.python.org/ftp/python/3.14.9/python-3.14.9-embed-amd64.zip",
                            "3c01d7cfc666f746a6f064f60fb2156ab0ec464d3d738ab796371a46a9bb24a2", 12609248, 30LL << 20, nullptr,
                            "python.org", nullptr};
inline const Tool ZIG = {"zig", "0.13.0",
                         "https://files.pythonhosted.org/packages/e0/0c/66f4710aedf5544e15779ff9c6e770322986e15daf9299b1a4df0be19e09/"
                         "ziglang-0.13.0-py3-none-win_amd64.whl",
                         "b64b2aa936ebbfeecfbb2611df331a5474edebe1246b98c2f56d6ae4d58b71fc", 80418705, 270LL << 20, "ziglang/",
                         "PyPI", ZIG_KEEP};
// Zig from its own site, when PyPI can't give it (a provider's DNS answered 127.9.9.9 for files.pythonhosted.org): the
// official zip, the very files the wheel has
inline const Tool ZIG_ORG = {"zig", "0.13.0", "https://ziglang.org/download/0.13.0/zig-windows-x86_64-0.13.0.zip",
                             "d859994725ef9402381e557c60bb57497215682e355204d754ee3df75ee3c158", 79163968, 270LL << 20,
                             "zig-windows-x86_64-0.13.0/", "ziglang.org", ZIG_KEEP};
// llvm-mingw 20241217 (UCRT, x86_64 host), GitHub's release of its maker; the same files the project's own tools/build_game.py
// downloads for a build by hand on Windows
inline const Tool LLVM = {"llvm-mingw", "20241217",
                          "https://github.com/mstorsjo/llvm-mingw/releases/download/20241217/llvm-mingw-20241217-ucrt-x86_64.zip",
                          "f4f3ad8616c4183ce7b0d72df634400945b41ea9816145fc2430df6003455db7", 149273202, 300LL << 20,
                          "llvm-mingw-20241217-ucrt-x86_64/", "GitHub", LLVM_KEEP};

// The tools of a run and the compiler they bring (the build's environment names it for zigcc.exe)
struct ToolSet {
    const Tool* tools[2];       // Python, and the C compiler's
    const char* compiler_var;   // the environment variable zigcc.exe reads (MH4U_ZIG: zig.exe; MH4U_CLANG: the target-named clang)
    const char* compiler_path;  // the compiler's path under the tool's folder
};
inline const ToolSet ON_WINDOWS = {{&PYTHON, &ZIG}, "MH4U_ZIG", "zig\\zig.exe"};
inline const ToolSet UNDER_WINE = {{&PYTHON, &LLVM}, "MH4U_CLANG", "llvm-mingw\\bin\\x86_64-w64-mingw32-clang.exe"};

// Wine (and Proton, which is Wine) says so: ntdll exports wine_get_version, which Windows doesn't. In a test build
// (MH4UHF_TEST_HOOKS), MH4U_BUILDER_WINE=1 or 0 says what it would answer.
inline bool on_wine() {
#ifdef MH4UHF_TEST_HOOKS
    char v[8];
    DWORD n = GetEnvironmentVariableA("MH4U_BUILDER_WINE", v, sizeof v);
    if (n > 0 && n < sizeof v) return v[0] == '1';
#endif
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    return nt && GetProcAddress(nt, "wine_get_version") != nullptr;
}
inline const ToolSet& tool_set(bool wine) { return wine ? UNDER_WINE : ON_WINDOWS; }

// Is `name` (under the archive's prefix) one the tool keeps
inline bool keeps(const Tool* t, const char* name) {
    if (!t->keep) return true;
    for (const char* const* k = t->keep; *k; k++) {
        size_t n = strlen(*k);
        if ((*k)[n - 1] == '/' ? !strncmp(name, *k, n) : !strcmp(name, *k)) return true;
    }
    return false;
}

}  // namespace pcbt
// END heavenfall
