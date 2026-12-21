"""Check explicit native package selection without invoking a compiler."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from check_xrt_native_runs import check_inputs, closure, digest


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
