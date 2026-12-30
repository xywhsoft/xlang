"""Check the scratch/evidence boundary shared by the per-package benchmark CLIs."""

from contextlib import redirect_stdout
from io import StringIO
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock

import check_xhttp_server_bench as bench


class BenchmarkRecords(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.out = self.root / "report"
        self.kept = self.root / "prior"
        self.kept.write_bytes(b"keep")

    def run_case(self, runner):
        log = StringIO()
        with redirect_stdout(log):
            bench.measure_records(runner, self.root / "xl", self.out, "locals", "dynamic", 2, 12,
                                  ("first", "last"), xhttp_build=None)
        return log.getvalue().splitlines()

    def make_image(self, xl, work, workload, mode, pairs, warm, *, xhttp_build):
        self.assertFalse(work.exists())
        self.assertEqual(work.parent.parent, self.root)
        # The mail runner also generates source outside the image directory.
        side = work.with_name(work.name + "-source")
        side.mkdir()
        (side / "locals.xl").write_bytes(b"generated")
        work.mkdir()
        (work / "provider.dll").write_bytes(b"provider")
        image = work / ("locals-bench.exe" if os.name == "nt" else "locals-bench")
        image.write_bytes(b"image")
        inputs = work / "inputs.json"
        inputs.write_text(json.dumps({"artifact": {"path": str(image), "sha256": bench.sha256(image)}}))
        for name in ("first", "last"):
            case = work / name
            case.mkdir()
            samples = case / "samples.jsonl"
            samples.write_bytes(b"{}\n")
            (case / "side.log").write_bytes(b"transient")
            (case / "report.json").write_text(json.dumps(dict(
                scenario=name, samplesSha256=bench.sha256(samples), inputsSha256=bench.sha256(inputs),
                imageSha256=bench.sha256(image))))

    def test_cli_keeps_only_the_complete_records(self):
        logs = self.run_case(self.make_image)
        self.assertEqual(logs, [str(self.out / name / "report.json") for name in ("first", "last")])
        self.assertEqual(set(self.root.iterdir()), {self.kept, self.out})
        self.assertEqual({p.relative_to(self.out).as_posix() for p in self.out.rglob("*") if p.is_file()},
                         {"inputs.json", "first/samples.jsonl", "first/report.json",
                          "last/samples.jsonl", "last/report.json"})

    def test_cancellation_and_compiler_failure_clean_sibling_sources_too(self):
        for error in (KeyboardInterrupt, RuntimeError):
            def interrupted(*args, **kw):
                self.make_image(*args, **kw)
                raise error()
            with self.assertRaises(error):
                self.run_case(interrupted)
            self.assertEqual(list(self.root.iterdir()), [self.kept])

    def test_mutation_does_not_publish_a_partial_set(self):
        for kind in ("input", "image", "last"):
            def changed(xl, work, *args, **kw):
                self.make_image(xl, work, *args, **kw)
                if kind == "image":
                    path = next(work.glob("locals-bench*"))
                elif kind == "input":
                    path = work / "inputs.json"
                else:
                    path = work / "last/samples.jsonl"
                with path.open("ab") as stream:
                    stream.write(b" ")
            with self.assertRaises(ValueError):
                self.run_case(changed)
            self.assertEqual(list(self.root.iterdir()), [self.kept])

    def test_existing_output_is_untouched_even_if_created_during_run(self):
        def collision(*args, **kw):
            self.make_image(*args, **kw)
            self.out.mkdir()
            (self.out / "prior").write_bytes(b"keep")
        with self.assertRaises(FileExistsError):
            self.run_case(collision)
        runner = Mock()
        with self.assertRaises(FileExistsError):
            self.run_case(runner)
        runner.assert_not_called()
        self.assertEqual(set(self.root.iterdir()), {self.kept, self.out})
        self.assertEqual((self.out / "prior").read_bytes(), b"keep")


if __name__ == "__main__":
    unittest.main()
