"""Check release coverage accounting and baseline gates without running a compiler."""
from copy import deepcopy
import json
from pathlib import Path
import tempfile
import unittest

from check_xlpm_native import previous_packages, sha, write
from xlpm_release_check import FORMAT, html_report, inventory, regressions, summarize


def fixture():
    sdk = {"<unsafe>": {"version": "2.0.0", "documented": False},
           "math": {"version": "1.0.0", "documented": True}}
    rows = [dict(suite="core", restored=True, linked=True, ran=True, tested=["math"],
                 packages={"math": "1.0.0", "<unsafe>": "2.0.0"},
                 warm=dict(hits=1, requests=2, archiveBytes=1024, downloadedBytes=0))]
    group = dict(sdk=sdk, published=None, results=rows, summary=summarize(sdk, None, rows))
    return dict(format=FORMAT, created="2026-12-20", targets={"linux_x64": group}, failures=[])


class ReleaseChecks(unittest.TestCase):
    def test_replay_stages_old_support_and_rejects_damaged_objects(self):
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory)
            source = base/"old"
            objects = source/"cache/objects"
            objects.mkdir(parents=True)
            target = "win_x64"
            support = Path(".xlang/pm/app.xlp")/target/"_common/abi.h"
            (source/support).parent.mkdir(parents=True)
            (source/support).write_bytes(b"old headers")
            graph = {}
            for name in ("_xge_native", "xge", "xui"):
                temp = objects/"package"
                temp.write_bytes(name.encode())
                digest = sha(temp)
                obj = temp.rename(objects/(digest+".xlpkg"))
                graph[name] = dict(sha256=digest, source="sdk")
            lock = source/"app.xlp.lock.json"
            write(lock, dict(targets={target: graph}))
            write(source/"evidence.json", dict(target=target, linked=True, lock=sha(lock)))
            direct = ("xge", "xui")
            work = base/"new"
            self.assertEqual(previous_packages(source, work, target, direct), graph)
            self.assertEqual((work/"previous"/support).read_bytes(), b"old headers")
            self.assertFalse((work/"cache").exists())
            self.assertFalse((work/".xlang").exists())
            obj.write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "damaged"):
                previous_packages(source, base/"bad", target, direct)
            lock.write_bytes(b"{}")
            with self.assertRaisesRegex(ValueError, "lock"):
                previous_packages(source, base/"invalid", target, direct)

    def test_inventory(self):
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory)
            for folder, version in [("packages/common", "1.0.0"), ("targets/linux_x64/extlibs", "2.0.0")]:
                pkg = base/"toolchains"/folder/"math"
                pkg.mkdir(parents=True)
                (pkg/"xlang.package.json").write_text(json.dumps(dict(name="math", version=version, abiVersion="1")))
                if version == "1.0.0":
                    (pkg/"README.md").write_text("Math")
            self.assertTrue(inventory(base, "android_arm64")["math"]["documented"])
            linux = inventory(base, "linux_x64")["math"]
            self.assertFalse(linux["documented"])
            self.assertEqual(linux["version"], "2.0.0")

    def test_counts_and_html(self):
        report = fixture()
        group = report["targets"]["linux_x64"]
        s = group["summary"]
        self.assertIsNone(s["listed"])
        self.assertEqual((s["documented"], s["linked"], s["tested"]), (1, 2, 1))
        self.assertEqual((s["hits"], s["requests"], s["downloadedBytes"]), (1, 2, 0))
        s = summarize(group["sdk"], {"extra": ["1.0.0", "1.1.0"]}, group["results"])
        self.assertEqual((s["listed"], s["listedVersions"]), (1, 2))
        html = html_report(report)
        self.assertNotIn("<unsafe>", html)
        self.assertIn("&lt;unsafe&gt;", html)
        self.assertIn("未知", html)

    def test_previously_passing_coverage_is_required(self):
        before = fixture()
        after = deepcopy(before)
        self.assertEqual(regressions(before, after), [])
        before["targets"]["linux_x64"]["published"] = {}
        group = after["targets"]["linux_x64"]
        group["sdk"].pop("math")
        group["results"][0].update(ran=False, tested=[], warm=None)
        losses = regressions(before, after)
        for fragment in ("lost ran", "lost tested", "removed from SDK", "coverage unknown", "lost warm"):
            self.assertTrue(any(fragment in loss for loss in losses), losses)
        after["targets"] = {}
        self.assertEqual(regressions(before, after), ["linux_x64 missing"])


if __name__ == "__main__":
    unittest.main()
