"""Exercise the XRT paired workload index and the result verifier without a compiler."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import check_xrt_bench as bench


class PairedBenchTests(unittest.TestCase):
    def setUp(self):
        work = TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name).resolve()

    def test_catalog_and_both_linkages(self):
        chosen = bench.selection(None, "both")
        self.assertEqual(len(bench.CASES), 25)
        self.assertEqual(len(chosen), 49)
        for name, case in bench.CASES.items():
            modes = {mode for key, mode in chosen if key == name}
            self.assertEqual(modes, {"resident"} if name == "xacme" else {"static", "dynamic"})
            self.assertTrue(case.scenarios)
            self.assertEqual(len(case.scenarios), len(set(case.scenarios)))
            self.assertNotIn(name, case.dependencies)
            self.assertTrue(set(case.dependencies) <= bench.CASES.keys())
            root = bench.BINDINGS / name / "bench"
            for file in (case.source + ".xl", case.reference + ".c"):
                self.assertTrue((root / file).is_file(), (name, file))

    def test_selection(self):
        self.assertEqual(bench.selection(["xws", "xacme"], "dynamic"),
                         [("xacme", "resident"), ("xws", "dynamic")])
        for names, linkage in ((["xwork"] * 2, "static"), (["xruntime"], "static"), (None, "missing")):
            with self.assertRaises(ValueError):
                bench.selection(names, linkage)

    def test_limits_and_isolation(self):
        xl = self.root / "sdk/xl"
        for pairs, warm in ((0, 16), (1, 0), (2, 1001)):
            with self.assertRaisesRegex(ValueError, "positive pairs"):
                bench.measure(xl, self.root / "out", None, "both", pairs, warm)
        for out in (xl.parent, xl.parent / "run", bench.BINDINGS / "test", bench.ROOT / "release/results"):
            with self.assertRaisesRegex(ValueError, "outside the SDK"):
                bench.measure(xl, out, None, "both", 1, 10)

    def test_sources_and_resident_header(self):
        packages = self.root / "extlibs"
        source, ref = self.root / "program.xl", self.root / "reference.c"
        decl = packages / "xacme/upstream/xacme_decl.h"
        files = []
        for path in (source, ref, decl, packages / "xacme/xlang.package.json"):
            path.parent.mkdir(exist_ok=True, parents=True)
            path.write_bytes(b"original")
            files.append(dict(path=str(path), sha256=bench.digest(path)))
        inputs = self.root / "inputs.json"
        args = (inputs, packages, "xacme", bench.CASES["xacme"], source, ref)
        inputs.write_text(json.dumps(dict(complete=True, files=files)))
        bench.verify_sources(*args)
        for item in (source, ref, decl):
            item.write_bytes(b"stale")
            with self.assertRaisesRegex(ValueError, "changed benchmark input"):
                bench.verify_sources(*args)
            item.write_bytes(b"original")
        for changed in (dict(complete=False), dict(complete=True, XLANG_PACKAGE_PATH="other")):
            inputs.write_text(json.dumps(dict(files=files, **changed)))
            with self.assertRaisesRegex(ValueError, "overridden"):
                bench.verify_sources(*args)

    def test_pair_recomputation_rejects_changed_artifacts_and_derived_values(self):
        src = self.root / "case"
        src.mkdir()
        raw = src / "samples.jsonl"
        image = self.root / "sample"
        inputs = self.root / "inputs.json"
        image.write_bytes(b"image")
        inputs.write_bytes(b"{}")
        raw.write_text("".join(json.dumps(dict(pair=1, kind=kind, stdout="1 0.001 2 0\n4 0.002 4 0")) + "\n"
                               for kind in ("c", "xlang")))
        args = (src, image, "compiler", "static", 1, 4)
        report = dict(linkage="static", pairs=1, warm=4, compilerSha256="compiler",
                      imageSha256=bench.digest(image), inputsSha256=bench.digest(inputs),
                      samplesSha256=bench.digest(raw), measurements=bench.summarize(raw, 1, 4))
        (src / "report.json").write_text(json.dumps(report))
        self.assertEqual(bench.verify_pair(*args), report)
        for path in (image, raw, inputs):
            saved = path.read_bytes()
            path.write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "stale"):
                bench.verify_pair(*args)
            path.write_bytes(saved)
        for key, value in (("linkage", "dynamic"), ("compilerSha256", "another"), ("pairs", 5),
                           ("warm", 8), ("measurements", {})):
            (src / "report.json").write_text(json.dumps({**report, key: value}))
            with self.assertRaisesRegex(ValueError, "stale"):
                bench.verify_pair(*args)

    def test_sample_shape_and_order(self):
        raw = self.root / "samples.jsonl"
        for count, order, seconds in ((4, ("xlang", "c"), "1"), (4, ("c",), "1"),
                                      (3, ("c", "xlang"), "1"), (4, ("c", "xlang"), "nan")):
            raw.write_text("".join(json.dumps(dict(pair=1, kind=kind,
                                                   stdout=f"1 0.001 2 0\n{count} {seconds} 4 0")) + "\n"
                                   for kind in order))
            with self.assertRaises(ValueError):
                bench.summarize(raw, 1, 4)


if __name__ == "__main__":
    unittest.main()
