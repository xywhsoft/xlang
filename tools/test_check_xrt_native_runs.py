"""Check explicit native package selection without invoking a compiler."""

import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from check_xrt_native_runs import CASES, check_inputs, closure, digest, exercise_module, starter_module, verify


class NativeRunCleanup(unittest.TestCase):
    def test_failure_or_interruption_discards_only_the_fresh_build(self):
        for failure in (RuntimeError("failed JIT"), KeyboardInterrupt()):
            with self.subTest(failure=type(failure).__name__), TemporaryDirectory() as tmp:
                stage = Path(tmp).resolve()
                out = stage / "results"
                check = dict(passed=1, total=1, packages=dict.fromkeys(CASES), toolchain={}, extlibsSha256="kit")
                report = stage / "report.json"
                report.write_text(json.dumps(check), encoding="utf8")
                before = digest(report)
                marker = stage / "prior"
                marker.write_bytes(b"keep")
                inherited = os.environ.get("TEMP")
                called = []

                def interrupt(command, work, env, expected, **kwargs):
                    called.append(work)
                    self.assertEqual(work.parent, out)
                    self.assertEqual({env[k] for k in ("TMP", "TEMP", "TMPDIR")}, {str(work / "tmp")})
                    (work / "tmp/partial.o").write_bytes(b"temporary")
                    (work / "image").write_bytes(b"temporary")
                    raise failure

                with patch("check_xrt_native_runs.tree_hash", return_value="kit"), \
                        patch("check_xrt_native_runs.providers", return_value=({"xhttp": []}, {})), \
                        patch("check_xrt_native_runs.run", side_effect=interrupt):
                    if isinstance(failure, KeyboardInterrupt):
                        with self.assertRaises(KeyboardInterrupt):
                            verify(stage, out, 1, 30, ["xhttp"])
                        self.assertEqual(list(out.iterdir()), [])
                    else:
                        self.assertFalse(verify(stage, out, 1, 30, ["xhttp"]))
                        self.assertEqual(list(out.iterdir()), [out / "report.json"])
                        recorded = json.loads((out / "report.json").read_bytes())
                        self.assertEqual(recorded["cases"]["xhttp"]["error"], "failed JIT")
                self.assertEqual(len(called), 1)
                self.assertFalse(called[0].exists())
                self.assertEqual(os.environ.get("TEMP"), inherited)
                self.assertEqual(marker.read_bytes(), b"keep")
                self.assertEqual(digest(report), before)


class SharedStarters(unittest.TestCase):
    def test_scheduler_helper_stays_outside_entry(self):
        text = ("import xcron\nfunc notify() as bool\n    return true\nend\n"
                "auto scheduler = open()\nscheduler.close()\n")
        adapted = starter_module("xcron", text)
        self.assertLess(adapted.index("func notify()"), adapted.index('export "exercise_xrt"'))
        self.assertIn("    auto scheduler = open()\n    scheduler.close()\n", adapted)

    def test_do_not_guess_a_new_entry(self):
        for text in ("import xjwt\nprintln(1)", "import xjwt\nstring secret = value\nimport later"):
            with self.subTest(), self.assertRaises(ValueError):
                starter_module("xjwt", text)

    def test_multiline_consumer_keeps_order_across_both_calls(self):
        marker = "shared consumer and selected providers physically unloaded"
        with TemporaryDirectory() as folder, patch("check_xrt_shared_consumer.subprocess.run") as run:
            image = Path(folder) / "consumer.so"
            image.write_bytes(b"fixture")
            run.return_value.returncode = 0
            run.return_value.stderr = b""
            for text in (marker + "\na\nb\na\nb", "a\nb\na\nb\n" + marker):
                run.return_value.stdout = text.encode()
                self.assertEqual(exercise_module(image, [], {}, "a\nb"), text)
            run.return_value.stdout = ("a\na\nb\nb\n" + marker).encode()
            with self.assertRaisesRegex(RuntimeError, "unexpected output"):
                exercise_module(image, [], {}, "a\nb")


class NativeInputs(unittest.TestCase):
    def setUp(self):
        d = TemporaryDirectory()
        self.addCleanup(d.cleanup)
        self.root = Path(d.name).resolve()
        self.graph = {"app": {"left", "right"}, "left": {"common"}, "right": {"common"}, "common": set()}
        self.selected = closure(self.graph, "app")
        self.src = self.file("app/examples/first.xl")
        self.manifests = [self.file(name + "/xlang.package.json") for name in self.graph]
        self.variants = {name: dict(dynamic=self.file(name + "/native/library.so"),
                                    static=self.file(name + "/native/static/lib.a"),
                                    manifest=self.file(name + "/native/static/xlang.package.json"))
                         for name in self.graph}

    def file(self, key):
        target = self.root / key
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(key.encode("utf8"))
        return target

    def report(self, mode):
        files = [self.src, *self.manifests]
        for row in self.variants.values():
            files.append(row[mode])
            if mode == "static":
                files.append(row["manifest"])
        return dict(complete=True, files=[dict(path=str(p), sha256=digest(p)) for p in files])

    def check(self, mode, report):
        return check_inputs(self.root, self.src, self.selected, self.variants, mode, report)

    def test_shared_helper_must_be_an_unchanged_input(self):
        helper = self.file("app/examples/loopback_peer.xl")
        report = self.report("dynamic")

        def check():
            return check_inputs(self.root, self.src, self.selected, self.variants,
                                "dynamic", report, helpers=[helper])

        self.assertRaisesRegex(ValueError, "input mismatch", check)
        report["files"].append(dict(path=str(helper), sha256=digest(helper)))
        check()
        helper.write_bytes(b"new content")
        self.assertRaisesRegex(ValueError, "input mismatch", check)

    def test_transitive_provider_appears_once(self):
        self.assertEqual(self.selected, self.graph.keys())
        for mode in ("static", "dynamic"):
            self.assertEqual(self.check(mode, self.report(mode)),
                             {k: digest(v[mode]) for k, v in self.variants.items()})

    def test_omit_or_mix_providers(self):
        report = self.report("dynamic")
        last = report["files"].pop()
        self.assertRaisesRegex(ValueError, "provider selection", self.check, "dynamic", report)
        extra = self.variants["app"]["static"]
        report["files"].extend([last, dict(path=str(extra), sha256=digest(extra))])
        self.assertRaisesRegex(ValueError, "provider selection", self.check, "dynamic", report)

    def test_external_or_stale_inputs(self):
        report = self.report("static")
        report["files"][-1]["sha256"] = "0" * 64
        self.assertRaisesRegex(ValueError, "mismatch", self.check, "static", report)
        report["XLANG_PACKAGE_PATH"] = str(self.root)
        self.assertRaisesRegex(ValueError, "package override", self.check, "static", report)

    def test_static_manifest_is_required(self):
        report = self.report("static")
        report["files"].pop()
        self.assertRaisesRegex(ValueError, "package selection", self.check, "static", report)


if __name__ == "__main__":
    unittest.main()
