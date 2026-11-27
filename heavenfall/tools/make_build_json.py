#!/usr/bin/env python3
"""Writes the build file of an app release: what the phone needs to know, before it downloads the release, about the game's
code library the release builds.

    {"library_id": "<16 hex>", "objects_key": "<16 hex>"}

`library_id` is the id of the tools the release builds the library with (mh4n tools/build_game.py `code_library_id`, the
one the APK carries in assets/code_library_id.txt). `objects_key` is what the objects' cache keys every unit by apart
from its C: the compile flags, the compiler and the runtime's headers (`objects_key`). The same id as the installed
library: no build; another id and the same key: the units that changed; another key: every unit from zero.

Usage: make_build_json.py --out Heavenfall-android-build.json
"""
import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MH4N_TOOLS = os.path.join(os.path.dirname(os.path.dirname(HERE)), "mh4n", "tools")
HEX = re.compile(r"[0-9a-f]{16}")


def build_info(tools=MH4N_TOOLS):
    """The file's content as a dict, from the tools in `tools` (mh4n's tools folder)."""
    sys.path.insert(0, tools)
    try:
        import build_game
        info = {"library_id": build_game.code_library_id(True, False), "objects_key": build_game.objects_key()}
    finally:
        sys.path.remove(tools)
    for name, value in info.items():
        if not HEX.fullmatch(value):
            raise ValueError(f"{name} is not 16 lower-case hex digits: {value!r}")
    return info


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", required=True)
    ap.add_argument("--tools", default=MH4N_TOOLS, help="mh4n's tools folder (default: this repository's)")
    args = ap.parse_args(argv)
    try:
        data = build_info(args.tools)
    except (ValueError, OSError, ImportError) as e:
        print(f"make_build_json: {e}", file=sys.stderr)
        return 1
    with open(args.out, "w", encoding="utf-8", newline="\n") as f:
        json.dump(data, f, indent=2)
        f.write("\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
