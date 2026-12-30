"""Test CLI cleanup for the older per-process AOT/JIT benchmarks."""

from contextlib import redirect_stdout
from io import StringIO
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from xrt_bench_records import run_standalone, sha256


class StandaloneRecords(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.out = self.root / "measurements"
        self.xl = self.root / "xl"
        self.xl.write_bytes(b"compiler")

    def run_case(self, runner, *args, **kwargs):
        with redirect_stdout(StringIO()):
            run_standalone(runner, self.xl, self.out, *args, **kwargs)

    def generate(self, xl, work, *, mqtt=(), jwt=False):
        self.assertEqual(xl, self.xl)
        self.assertFalse(work.exists())
        self.assertEqual(work.parent.parent, self.root)
        work.mkdir()
        image = work / "test-bench.exe"
        image.write_bytes(b"program")
        (work / "test.dll").write_bytes(b"provider")
        (work / "unrelated.log").write_bytes(b"scratch")
        inputs = work / ("inputs.json" if mqtt else "aot-input.json")
        inputs.write_text(json.dumps({"artifact": {"path": str(image), "sha256": sha256(image).upper()}}))
        modes = mqtt or ["aot-c-first", "aot-xlang-first", "jit-c-first", "jit-xlang-first"]
        for name in modes:
            (work / (name + ".log")).write_bytes(b"samples")
        result = {"aotBuildReportSha256" if jwt else "aotInputReportSha256": sha256(inputs),
                  "aotBinarySha256" if mqtt else "aotSha256": sha256(image)}
        runs = {mode: {"count": 20} for mode in modes}
        if mqtt:
            (work / "bench.json").write_text(json.dumps({**result, **runs}))
        else:
            return {**result, "runs": runs}

    def check_records(self, names):
        self.assertEqual(set(self.root.iterdir()), {self.xl, self.out})
        self.assertEqual({p.name for p in self.out.iterdir()}, set(names))
        self.assertEqual(self.xl.read_bytes(), b"compiler")

    def test_both_sampling_orders_and_input_receipt(self):
        for mode in ("normal", "jwt"):
            self.out = self.root / mode
            self.run_case(self.generate, jwt=mode == "jwt")
            self.check_records(["aot-input.json", "summary.json", "aot-c-first.log", "jit-c-first.log",
                                "aot-xlang-first.log", "jit-xlang-first.log"])
            for file in self.out.iterdir():
                file.unlink()
            self.out.rmdir()

    def test_mqtt_worker(self):
        self.run_case(self.generate, mqtt=("aotStatic", "jitDynamic"))
        self.check_records(["inputs.json", "bench.json", "aotStatic.log", "jitDynamic.log"])

    def test_mqtt_static_only(self):
        self.run_case(self.generate, mqtt=("staticAot",))
        self.check_records(["inputs.json", "bench.json", "staticAot.log"])

    def test_mqtt_store(self):
        self.run_case(self.generate, mqtt=("staticAot", "dynamicJit"))
        self.check_records(["inputs.json", "bench.json", "staticAot.log", "dynamicJit.log"])

    def test_cancellation_and_compile_failure(self):
        for error in (KeyboardInterrupt, RuntimeError):
            def stop(xl, work):
                self.generate(xl, work)
                raise error()
            with self.assertRaises(error):
                self.run_case(stop)
            self.assertEqual(list(self.root.iterdir()), [self.xl])

    def test_mismatch_or_missing_samples(self):
        for name in ("test-bench.exe", "aot-input.json", "jit-xlang-first.log", "runs"):
            def incomplete(xl, work):
                result = self.generate(xl, work)
                if name == "runs":
                    result["runs"].pop("aot-c-first")
                elif name == "aot-input.json":
                    with (work / name).open("ab") as stream:
                        stream.write(b" ")
                else:
                    (work / name).write_bytes(b"")
                return result
            with self.assertRaises(ValueError):
                self.run_case(incomplete)
            self.assertEqual(list(self.root.iterdir()), [self.xl])

    def test_collision_never_runs_or_overwrites(self):
        self.out.mkdir()
        keep = self.out / "prior"
        keep.write_bytes(b"prior")
        with self.assertRaises(FileExistsError):
            self.run_case(self.fail)
        self.check_records(["prior"])
        self.assertEqual(keep.read_bytes(), b"prior")


if __name__ == "__main__":
    unittest.main()
