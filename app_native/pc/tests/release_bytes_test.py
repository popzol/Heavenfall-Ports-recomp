"""The PC program built for release holds no test hook (the contract: release bytes hold none of it) and names this fork's own page.

    python app_native/pc/tests/release_bytes_test.py <MH4UHeavenfallPC.exe>

Test builds (CMake's MH4UHF_TEST_HOOKS, scripts/build_pc.sh HOOKS=1) read MH4UHF_TEST_API (a local test release),
MH4UHF_NO_SELF_UPDATE and MH4U_TEST_PIDS; a release must not carry the names of any. Its version resource says the official
downloads are at github.com/popzol/Heavenfall-Ports-recomp, not only khorne-hub's links. Exit code: the number of checks that failed.
"""
import sys
from pathlib import Path

HOOKS = ["MH4UHF_TEST_API", "MH4UHF_NO_SELF_UPDATE", "MH4U_TEST_PIDS", "MH4U_BUILDER_WINE", "MH4U_ZIGCC_PRINT"]


def main():
    data = Path(sys.argv[1]).read_bytes()
    failures = 0
    for name in HOOKS:
        found = name.encode("ascii") in data or name.encode("utf-16-le") in data
        if found:
            print("FAIL: the release program holds the test hook", name)
            failures += 1
    # (zigcc.exe, beside the program: the builder's compiler launcher, with a test hook of its own)
    zigcc = Path(sys.argv[1]).with_name("zigcc.exe")
    if zigcc.exists():
        launcher = zigcc.read_bytes()
        for name in HOOKS:
            if name.encode("ascii") in launcher or name.encode("utf-16-le") in launcher:
                print("FAIL: the release's zigcc.exe holds the test hook", name)
                failures += 1
    page = "github.com/popzol/Heavenfall-Ports-recomp"
    if page.encode("utf-16-le") not in data and page.encode("ascii") not in data:
        print("FAIL: the version resource does not name", page)
        failures += 1
    print("release_bytes_test:", "all passed" if not failures else f"{failures} FAILED")
    return failures


if __name__ == "__main__":
    sys.exit(main())
