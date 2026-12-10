"""A real run of the PC program's own update: two real builds, an older one (a test build, CMake's MH4UHF_TEST_HOOKS, which
reads MH4UHF_TEST_API) and a newer release's zip, served from a local test release.

    python app_native/pc/tests/self_update_run.py <older program folder> <newer MH4UHeavenfallPC-windows.zip> <its version> [scratch]

Scratch copies of the older folder are started: it must find the release, download and check the zip, put its files in place,
see the new program answer `--version` with the tag, and start it; the new program, at its start, deletes the leftovers.
A second run serves the same zip under a tag the new program does not answer to: nothing may change. The program opens its
window (the game folder screen) in each; it is closed through the window's own close message, never killed, only the process
this test started (its id is read from the program's own record, MH4U_TEST_PIDS). Exit code: the number of checks that failed.
"""
import ctypes
import hashlib
import http.server
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import zipfile
from ctypes import wintypes
from pathlib import Path

REPO = "popzol/Heavenfall-Ports-recomp"
ASSET = "MH4UHeavenfallPC-windows.zip"
EXE = "MH4UHeavenfallPC.exe"
failures = 0


def check(cond, what):
    global failures
    if not cond:
        failures += 1
        print("FAIL:", what)


class Handler(http.server.BaseHTTPRequestHandler):
    routes = {}

    def do_GET(self):
        body = self.routes.get(self.path)
        if body is None:
            self.send_response(404)
            self.end_headers()
            return
        self.send_response(200)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


def serve(tag, zip_bytes):
    digest = hashlib.sha256(zip_bytes).hexdigest()
    url = f"https://github.com/{REPO}/releases/download/{tag}/{ASSET}"
    Handler.routes = {
        f"/api/repos/{REPO}/releases/latest": json.dumps({
            "tag_name": tag,
            "assets": [{"name": ASSET, "size": len(zip_bytes), "digest": "sha256:" + digest, "browser_download_url": url}],
        }).encode(),
        f"/github/{REPO}/releases/download/{tag}/{ASSET}": zip_bytes,
    }


user32 = ctypes.windll.user32
user32.EnumWindows.argtypes = [ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM), wintypes.LPARAM]
user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
user32.IsWindowVisible.argtypes = [wintypes.HWND]
user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
WM_CLOSE = 0x0010


def windows_of(pid):
    found = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def each(hwnd, _):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user32.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True

    user32.EnumWindows(each, 0)
    return found


def process_exited(pid):
    """The exit code of a process this test started, or None while it runs."""
    handle = ctypes.windll.kernel32.OpenProcess(0x1000, False, pid)  # PROCESS_QUERY_LIMITED_INFORMATION
    if not handle:
        return -1
    code = wintypes.DWORD()
    ctypes.windll.kernel32.GetExitCodeProcess(handle, ctypes.byref(code))
    ctypes.windll.kernel32.CloseHandle(handle)
    return None if code.value == 259 else code.value  # STILL_ACTIVE


def close_window_of(pid, seconds=60):
    """Waits for the process's window, closes it with its own close message, and returns the exit code (None: it stayed)."""
    deadline = time.time() + seconds
    while time.time() < deadline and not windows_of(pid):
        if process_exited(pid) is not None:
            return process_exited(pid)
        time.sleep(0.25)
    for hwnd in windows_of(pid):
        user32.PostMessageW(hwnd, WM_CLOSE, 0, 0)
    while time.time() < deadline:
        code = process_exited(pid)
        if code is not None:
            return code
        time.sleep(0.25)
    return None


def version_of(exe):
    p = subprocess.run([str(exe), "--version"], capture_output=True, timeout=30)
    return p.stdout.decode().strip()


def folder_tree(path):
    return {str(p.relative_to(path)): (p.read_bytes() if p.is_file() else None) for p in sorted(Path(path).rglob("*"))}


def start(prog, home, port, pids):
    env = dict(os.environ, MH4U_HOME=str(home), MH4UHF_TEST_API=f"http://127.0.0.1:{port}", MH4U_TEST_PIDS=str(pids))
    return subprocess.Popen([str(prog / EXE)], env=env, cwd=str(prog))


def main():
    older = Path(sys.argv[1]).resolve()
    zip_path = Path(sys.argv[2]).resolve()
    newer_version = sys.argv[3]
    scratch = Path(sys.argv[4]) if len(sys.argv) > 4 else Path(tempfile.mkdtemp(prefix="pc_update_run_"))
    if scratch.exists():
        shutil.rmtree(scratch)
    scratch.mkdir(parents=True)
    old_version = version_of(older / EXE)
    check(old_version != newer_version, f"the two builds say {old_version} and {newer_version}")
    zip_bytes = zip_path.read_bytes()
    with zipfile.ZipFile(zip_path) as z:
        inside = {n.split("/", 1)[1]: z.read(n) for n in z.namelist() if not n.endswith("/") and n.split("/", 1)[1] in (EXE, "SDL3.dll", "zigcc.exe", "builder_tools.zip", "code_library_id.txt")}
    check(EXE in inside, "the zip has the exe")

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    port = server.server_address[1]
    threading.Thread(target=server.serve_forever, daemon=True).start()

    # ---- the update: the older program replaces itself and starts the new one
    prog, home, pids = scratch / "prog", scratch / "home", scratch / "pids.txt"
    shutil.copytree(older, prog)
    home.mkdir()
    (home / "mh4u-app.ini").write_text("[Interface]\nLanguage=en\n")  # (the player's own file)
    serve("v" + newer_version, zip_bytes)
    started = time.time()
    p = start(prog, home, port, pids)
    try:
        code = p.wait(timeout=180)
    except subprocess.TimeoutExpired:
        code = None
        close_window_of(p.pid, 5)
    check(code == 0, f"the older program ended with {code} (it must start the new one and end)")
    print(f"the older program ended after {time.time() - started:.1f} s")
    ids = [int(x) for x in pids.read_text().split()] if pids.exists() else []
    check(len(ids) == 1, f"one program started: {ids}")
    check(version_of(prog / EXE) == newer_version, f"the exe says {version_of(prog / EXE)}, not {newer_version}")
    for name, data in inside.items():
        check((prog / name).read_bytes() == data, f"{name} is the zip's")
    if ids:
        new_pid = ids[0]
        # (the new program's own start deletes the leftovers before it shows its window)
        end = close_window_of(new_pid)
        check(end in (0, -1), f"the new program ended with {end}")  # (-1: gone, its exit code no longer to read)
        left = [str(p.relative_to(prog)) for p in prog.rglob("*") if p.name.endswith((".old", ".undone")) or p.name in (".update_journal.json", ".update_new", ".update_dl")]
        check(not left, f"leftovers after the new program's start: {left}")
        check((home / "mh4u-app.ini").read_text().startswith("[Interface]"), "the player's own ini changed")
        log = (home / "log.txt").read_text(errors="replace") if (home / "log.txt").exists() else ""
        prev = (home / "log_prev.txt").read_text(errors="replace") if (home / "log_prev.txt").exists() else ""
        check("a newer version is out" in prev and "the new version is started" in prev, "the older program's log tells the update")
        check(f"MH4U Heavenfall PC {newer_version}" in log, "the new program's log names it")
        check("the game folder screen: left" in log, "the new program left through its own exit path")

    # ---- a release whose program does not answer to its tag: nothing changes
    prog2, home2, pids2 = scratch / "prog2", scratch / "home2", scratch / "pids2.txt"
    shutil.copytree(older, prog2)
    home2.mkdir()
    before = folder_tree(prog2)
    serve("v7.7.7", zip_bytes)
    p = start(prog2, home2, port, pids2)
    end = close_window_of(p.pid, 90)
    check(end in (0, -1), f"the program ended with {end} (it goes on as it is)")
    check("the game folder screen: left" in (home2 / "log.txt").read_text(errors="replace"), "the program left through its own exit path")
    after = folder_tree(prog2)
    check(after == before, "a refused release changed the program's folder")
    check(not pids2.exists(), "a program was started for a refused release")
    check("no update" in (home2 / "log.txt").read_text(errors="replace"), "the log says no update")

    server.shutdown()
    print("self_update_run:", "all passed" if not failures else f"{failures} FAILED")
    return failures


if __name__ == "__main__":
    sys.exit(main())
