"""Tests of make_release_json.py: the file has the shape the app's release rules accept (GitHub's `releases/latest`).

Run: python -m unittest discover -s heavenfall/tools
"""
import hashlib
import json
import os
import re
import tempfile
import unittest

import make_release_json as tool


def url_ok(url, prefix, name):
    """ReleaseRules.urlOk in Python: an https URL on the repository's own downloads that ends in the asset's name, with no
    dot segments (also percent-encoded), spaces, controls, backslashes, queries or fragments."""
    if not url.startswith(prefix) or not url.endswith("/" + name) or ".." in url:
        return False
    lower = url.lower()
    if "%2e" in lower or "%2f" in lower or "%5c" in lower:
        return False
    return not any(ord(c) <= 32 or ord(c) == 0x7F or c in "\\?#" for c in url)


class ReleaseJsonShape(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def file(self, name, data):
        path = os.path.join(self.dir.name, name)
        with open(path, "wb") as f:
            f.write(data)
        return path

    def test_every_field_the_apps_rules_read_is_there_and_exact(self):
        """A missing digest, a size that is not the file's or an address off the release's own downloads would make the
        app refuse its own release file (ReleaseRules.parse)."""
        apk = self.file("Heavenfall-android.apk", b"apk bytes" * 1000)
        checksum = self.file("Heavenfall-android.apk.sha256", b"abc  Heavenfall-android.apk\n")
        out = os.path.join(self.dir.name, "Heavenfall-android-release.json")
        self.assertEqual(0, tool.main(["--repository", "popzol/heavenfall-recomp-android", "--tag", "v0.1.0", "--out", out,
                                       apk, checksum]))
        with open(out, encoding="utf-8") as f:
            data = json.load(f)
        self.assertEqual({"tag_name", "assets"}, set(data))
        self.assertEqual("v0.1.0", data["tag_name"])
        by_name = {a["name"]: a for a in data["assets"]}
        self.assertEqual({"Heavenfall-android.apk", "Heavenfall-android.apk.sha256"}, set(by_name))
        for name, asset in by_name.items():
            self.assertEqual({"name", "size", "digest", "browser_download_url"}, set(asset))
            with open(os.path.join(self.dir.name, name), "rb") as f:
                content = f.read()
            self.assertEqual(len(content), asset["size"])
            self.assertIsInstance(asset["size"], int)
            self.assertEqual("sha256:" + hashlib.sha256(content).hexdigest(), asset["digest"])
            self.assertTrue(re.fullmatch(r"sha256:[0-9a-f]{64}", asset["digest"]))
            self.assertEqual("https://github.com/popzol/heavenfall-recomp-android/releases/download/v0.1.0/" + name,
                             asset["browser_download_url"])

    def test_both_release_files_list_every_asset_and_each_passes_its_repositorys_rule(self):
        """The old APKs read only the legacy file and accept only URLs under the OLD name (ReleaseRules.urlOk and its
        prefix, mirrored here and guarded against drift below); the new app and the PC program read the other file,
        under the new name. A legacy file with the new name, or one that misses the PC zip, would strand the old APKs or
        the PC program's update."""
        names = ("Heavenfall-android.apk", "Heavenfall-android.apk.sha256", "Heavenfall-android-build.json",
                 "MH4UHeavenfallPC-windows.zip", "MH4UHeavenfallPC-windows.zip.sha256")
        files = [self.file(n, n.encode() * 50) for n in names]
        new = os.path.join(self.dir.name, "Heavenfall-release.json")
        old = os.path.join(self.dir.name, "Heavenfall-android-release.json")
        self.assertEqual(0, tool.main(["--repository", "popzol/Heavenfall-Ports-recomp", "--tag", "v1.2.0", "--out", new,
                                       "--legacy-repository", "popzol/heavenfall-recomp-android", "--legacy-out", old,
                                       *files]))
        loaded = {}
        for path, repository in ((new, "popzol/Heavenfall-Ports-recomp"), (old, "popzol/heavenfall-recomp-android")):
            with open(path, encoding="utf-8") as f:
                data = json.load(f)
            loaded[repository] = data
            self.assertEqual("v1.2.0", data["tag_name"])
            self.assertEqual(set(names), {a["name"] for a in data["assets"]})
            prefix = "https://github.com/" + repository + "/releases/download/"
            for a in data["assets"]:
                self.assertTrue(url_ok(a["browser_download_url"], prefix, a["name"]), a)
        # the same bytes in both files; only the address differs
        strip = lambda d: [(a["name"], a["size"], a["digest"]) for a in d["assets"]]
        self.assertEqual(strip(loaded["popzol/Heavenfall-Ports-recomp"]), strip(loaded["popzol/heavenfall-recomp-android"]))
        # and the old APKs would refuse the new name's file: that is why there are two
        for a in loaded["popzol/Heavenfall-Ports-recomp"]["assets"]:
            self.assertFalse(url_ok(a["browser_download_url"], "https://github.com/popzol/heavenfall-recomp-android/"
                                    "releases/download/", a["name"]))

    def test_the_mirrored_rule_is_the_javas(self):
        """url_ok above stands for ReleaseRules.urlOk; if the Java rule changes this fails, so the legacy file is checked
        against the rule the installed APKs really run."""
        java = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "android", "app", "src", "main",
                            "java", "io", "github", "popzol", "heavenfall", "ReleaseRules.java")
        with open(java, encoding="utf-8") as f:
            source = f.read()
        for needle in ('"https://github.com/" + repository + "/releases/download/"',
                       '!url.startsWith(prefix) || !url.endsWith("/" + name)',
                       'url.contains("..")', '"%2e"', '"%2f"', '"%5c"', "c <= ' ' || c == 0x7f", "c == '?' || c == '#'"):
            self.assertIn(needle, source)

    def test_a_legacy_file_without_its_pair_or_with_a_bad_file_writes_nothing(self):
        """One release file without the other, or a half-written pair after a bad file, would publish a release only
        one generation of apps can read."""
        apk = self.file("a.apk", b"x")
        new = os.path.join(self.dir.name, "n.json")
        old = os.path.join(self.dir.name, "o.json")
        with self.assertRaises(SystemExit):
            tool.main(["--repository", "a/b", "--tag", "v1.0.0", "--out", new, "--legacy-repository", "c/d", apk])
        self.assertEqual(1, tool.main(["--repository", "a/b", "--tag", "v1.0.0", "--out", new, "--legacy-repository", "bad",
                                       "--legacy-out", old, apk]))
        self.assertFalse(os.path.exists(new) or os.path.exists(old))

    def test_what_is_not_a_release_is_refused(self):
        """A tag without a version, a repository that is not owner/name, a name with a slash or a missing file must stop
        the CI step, not publish a file the app cannot trust."""
        apk = self.file("a.apk", b"x")
        for repository, tag in (("noslash", "v0.1.0"), ("a/b", "0.1.0"), ("a/b", "v1.2"), ("a/b/c", "v0.1.0")):
            with self.assertRaises(ValueError, msg=(repository, tag)):
                tool.release(repository, tag, [apk])
        with self.assertRaises(ValueError):
            tool.release("a/b", "v0.1.0", [])
        with self.assertRaises(ValueError):
            tool.release("a/b", "v0.1.0", [apk, apk])
        out = os.path.join(self.dir.name, "x.json")
        self.assertEqual(1, tool.main(["--repository", "a/b", "--tag", "v0.1.0", "--out", out,
                                       os.path.join(self.dir.name, "missing.apk")]))
        self.assertFalse(os.path.exists(out))


if __name__ == "__main__":
    unittest.main()
