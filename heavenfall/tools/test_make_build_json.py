"""Tests of make_build_json.py: the build file an app release publishes has the two fields the phone's update check reads
(BuildInfo in the app), made from the same tools the APK is built with.

Run: python -m unittest discover -s heavenfall/tools
"""
import json
import os
import sys
import tempfile
import unittest

import make_build_json as tool


class BuildJson(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def test_the_file_has_exactly_the_two_fields_the_app_reads(self):
        """An extra or missing field, or a value that is not 16 hex digits, makes the app refuse the file (BuildInfo.parse)
        and count the release as 'a part' for ever."""
        out = os.path.join(self.dir.name, "Heavenfall-android-build.json")
        self.assertEqual(0, tool.main(["--out", out]))
        with open(out, encoding="utf-8") as f:
            data = json.load(f)
        self.assertEqual({"library_id", "objects_key"}, set(data))
        for value in data.values():
            self.assertRegex(value, r"[0-9a-f]{16}")

    def test_the_id_is_the_one_the_apk_is_given(self):
        """The id in the file must be the tools' own id (what build_apk writes into the APK), or an update would tell the
        phone it builds nothing when it builds everything."""
        sys.path.insert(0, tool.MH4N_TOOLS)
        try:
            import build_game
            expected = build_game.code_library_id(True, False)
        finally:
            sys.path.remove(tool.MH4N_TOOLS)
        self.assertEqual(expected, tool.build_info()["library_id"])

    def test_tools_that_give_no_key_stop_the_ci_step(self):
        """Tools whose id is not 16 hex digits must fail the step (return 1) and write nothing, not publish a file the
        phone cannot trust."""
        fake = os.path.join(self.dir.name, "tools")
        os.makedirs(fake)
        with open(os.path.join(fake, "build_game.py"), "w", encoding="utf-8") as f:
            f.write("def code_library_id(native=True, deterministic=False):\n    return 'not hex'\n"
                    "def objects_key():\n    return '0123456789abcdef'\n")
        saved = sys.modules.pop("build_game", None)

        def restore():
            sys.modules.pop("build_game", None)
            if saved is not None:
                sys.modules["build_game"] = saved
        self.addCleanup(restore)
        out = os.path.join(self.dir.name, "x.json")
        self.assertEqual(1, tool.main(["--out", out, "--tools", fake]))
        self.assertFalse(os.path.exists(out))


if __name__ == "__main__":
    unittest.main()
