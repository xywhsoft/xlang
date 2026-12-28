import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from check_xrt_example_parity import compare, report
from eco_packages import digest


def save(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data), encoding="utf8")
    return digest(path)


class ExampleParityTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        catalog = patch("check_xrt_example_parity.catalog", return_value={"demo": {"main": "ok"}})
        catalog.start()
        self.addCleanup(catalog.stop)
        self.win = self.fixture("win_x64")
        self.linux = self.fixture("linux_x64")

    def fixture(self, platform, helper=b"// shared lesson\n"):
        root = self.root / platform
        packages = root / "extlibs"
        package = packages / "demo"
        entry = package / "examples/main.xl"
        shared = packages / "common/examples/lib.xl"
        entry.parent.mkdir(parents=True, exist_ok=True)
        shared.parent.mkdir(parents=True, exist_ok=True)
        entry.write_bytes(b'from "../../common/examples/lib.xl" import hello\n')
        shared.write_bytes(helper)
        examples = {"extlibs/demo/examples/main.xl": dict(passed=True, sha256=digest(entry), role="program"),
                    "extlibs/common/examples/lib.xl": dict(passed=True, sha256=digest(shared), role="support")}
        archive = "native/static/libdemo.a"
        image = save(package / archive, platform)
        native = dict(platform=platform, linkage="static", sha256=image)
        link = save(package / "native/static/xlang.package.json", dict(name="demo", native=native))
        item = dict(manifestSha256=save(package / "xlang.package.json", dict(name="demo")),
                    static=dict(file=archive, sha256=image, manifestSha256=link))
        compiler = "xl.exe" if platform == "win_x64" else "xl"
        stage = root / "checked.json"
        checks = dict(passed=2, total=2, examples=examples, revision="abc", toolchain={compiler: "1" * 64},
                      extlibsSha256=digest(packages), packages={"demo": item}, exampleCounts={"demo": {"programs": 1}})
        row = dict(example="main", jit="ok", aot="ok", inputSha256="2" * 64, imageSha256="3" * 64,
                   archiveSha256=image)
        run = root / "run.json"
        save(run, dict(stagingSha256=save(stage, checks), revision="abc", cases={"demo/main": row},
                       reviewed=True, passed=1, total=1, packageCount=1, allPackages=True))
        return stage, packages, [run]

    def independent(self):
        stage, packages, (run,) = self.fixture("linux_x64")
        checks, _ = report(stage)
        inputs = self.root / "inputs"
        index = save(inputs / "sources.json", {k: v["sha256"] for k, v in checks["examples"].items()})
        review = save(inputs / "tools/xrt_example_outputs.py", "catalog")
        tools = {k: save(inputs / k, k) for k in ("xl", "libxlc.so", "libxl.so", "include/xrt.h")}
        checks.update(toolchain=tools, kitSha256="7" * 64, combinedImports=dict(packages=["demo"], passed=True))
        save(stage, checks)
        distribution = self.root / "distribution.json"
        native = dict(platform="linux_x64", sdkXrtHeaderSha256=tools["include/xrt.h"],
                      static=checks["packages"]["demo"]["static"])
        item = dict(sha256=digest(packages / "demo"), native=native)
        kit = save(distribution, dict(revision="abc", runtimeSha256=checks["kitSha256"], packages={"demo": item},
                                      exampleCounts=checks["exampleCounts"]))
        host = dict(platform="linux_x64", nativePackages=1, sdkXrtHeaderSha256=tools["include/xrt.h"],
                    librarySha256=tools["libxl.so"], compilerLibrarySha256=tools["libxlc.so"],
                    synchronousCallbackSymbols=["xl6SyncCallbackBeginV1", "xl6SyncCallbackBeginDirectV1"])
        identity = dict(packages=["demo"], sourceIndex=index, distribution=kit, runtime=checks["kitSha256"],
                        extlibsSha256=checks["extlibsSha256"], toolchain=tools, host=host, review=review)
        rows = report(run)[0]["cases"]
        rows["demo/main"]["sourceSha256"] = checks["examples"]["extlibs/demo/examples/main.xl"]["sha256"]
        save(run, dict(total=1, cases=rows, failures=[], identity=identity))
        return distribution, inputs

    def test_independent_linux_report_checks_the_same_sources(self):
        evidence = self.independent()
        result = compare(self.win, self.linux, linux_independent=evidence)
        self.assertTrue(result["passed"])
        self.assertEqual(result["linux"]["independentInputs"]["distribution"], digest(evidence[0]))
        with self.assertRaises(KeyError):
            compare(self.win, self.linux)
        self.linux[2].append(self.linux[2][0])
        with self.assertRaisesRegex(ValueError, "repeated run"):
            compare(self.win, self.linux, linux_independent=evidence)

    def test_independent_report_rejects_mixed_kits_and_incomplete_runs(self):
        path = self.linux[2][0]
        for fields, bad in [
            (("failures",), ["failed"]), (("total",), 2), (("identity", "packages"), ["demo", "demo"]),
            (("identity", "sourceIndex"), "stale"), (("identity", "distribution"), "stale"),
            (("identity", "extlibsSha256"), "stale"), (("identity", "review"), "stale"),
            (("identity", "runtime"), "stale"), (("identity", "toolchain", "xl"), "stale"),
            (("identity", "host", "librarySha256"), "stale"),
            (("identity", "host", "synchronousCallbackSymbols"), ["xl6SyncCallbackBeginV1"]),
            (("cases", "demo/main", "sourceSha256"), "stale"), (("cases", "demo/main", "aot"), "stale"),
        ]:
            with self.subTest(fields=fields), self.assertRaises(ValueError):
                evidence = self.independent()
                value, _ = report(path)
                dest = value
                for key in fields[:-1]:
                    dest = dest[key]
                dest[fields[-1]] = bad
                save(path, value)
                compare(self.win, self.linux, linux_independent=evidence)

    def test_independent_inputs_verify_bytes_and_support_files(self):
        for name in ("xl", "libxlc.so", "libxl.so", "include/xrt.h", "tools/xrt_example_outputs.py"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                evidence = self.independent()
                save(evidence[1] / name, "changed")
                compare(self.win, self.linux, linux_independent=evidence)
        evidence = self.independent()
        index = evidence[1] / "sources.json"
        data, _ = report(index)
        data.pop("extlibs/common/examples/lib.xl")
        save(index, data)
        with self.assertRaisesRegex(ValueError, "source index"):
            compare(self.win, self.linux, linux_independent=evidence)

    def test_platform_specific_binaries_and_identical_sources(self):
        result = compare(self.win, self.linux)
        self.assertTrue(result["passed"])
        self.assertEqual(result["matchingSourcesAndOutputs"], 1)
        self.assertNotEqual(result["windows"]["extlibsSha256"], result["linux"]["extlibsSha256"])

    def test_cross_package_helper_change_is_distinct_from_output_change(self):
        result = compare(self.win, self.fixture("linux_x64", b"// changed\n"))
        self.assertFalse(result["passed"])
        self.assertEqual(result["matchingOutputs"], 1)
        self.assertEqual(result["matchingSourcesAndOutputs"], 0)
        self.assertEqual(result["changedSources"], {"demo/main": ["common/examples/lib.xl"]})

    def test_catalog_growth_is_visible_even_if_missing_from_both(self):
        with patch("check_xrt_example_parity.catalog", return_value={"demo": {"main": "ok", "new": "ok"}}):
            result = compare(self.win, self.linux)
        self.assertFalse(result["passed"])
        self.assertEqual(result["missing"], {"windows": ["demo/new"], "linux": ["demo/new"]})

    def test_reject_wrong_output_archive_or_incomplete_evidence(self):
        path = self.linux[2][0]
        for name in ("jit", "aot", "archiveSha256", "inputSha256", "imageSha256"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                self.fixture("linux_x64")
                data, _ = report(path)
                data["cases"]["demo/main"][name] = "stale"
                save(path, data)
                compare(self.win, self.linux)

    def test_reject_foreign_archive_even_when_report_matches(self):
        stage, packages, runs = self.linux
        manifest = packages / "demo/native/static/xlang.package.json"
        content, _ = report(manifest)
        content["native"]["platform"] = "win_x64"
        checks, _ = report(stage)
        checks["packages"]["demo"]["static"]["manifestSha256"] = save(manifest, content)
        checks["extlibsSha256"] = digest(packages)
        run, _ = report(runs[0])
        run["stagingSha256"] = save(stage, checks)
        save(runs[0], run)
        with self.assertRaisesRegex(ValueError, "wrong static provider"):
            compare(self.win, self.linux)

    def test_missing_program_from_a_complete_run(self):
        stage, _, runs = self.linux
        checks, _ = report(stage)
        checks["examples"]["extlibs/demo/examples/another.xl"] = checks["examples"]["extlibs/demo/examples/main.xl"]
        checks["exampleCounts"]["demo"]["programs"] = 2
        checks["passed"] = checks["total"] = 3
        run, _ = report(runs[0])
        run["stagingSha256"] = save(stage, checks)
        save(runs[0], run)
        with self.assertRaisesRegex(ValueError, "incomplete or repeated run"):
            compare(self.win, self.linux)

    def test_reject_stale_stage_and_changed_package(self):
        stage, packages, _ = self.linux
        before = stage.read_bytes()
        stage.write_bytes(before + b"\n")
        with self.assertRaisesRegex(ValueError, "incompatible run"):
            compare(self.win, self.linux)
        stage.write_bytes(before)
        (packages / "common/examples/lib.xl").write_bytes(b"// different")
        with self.assertRaisesRegex(ValueError, "changed package tree"):
            compare(self.win, self.linux)

    def test_reject_wrong_platform_repeated_reports_and_duplicate_keys(self):
        with self.assertRaisesRegex(ValueError, "wrong platform"):
            compare(self.win, self.win)
        self.linux[2].append(self.linux[2][0])
        with self.assertRaisesRegex(ValueError, "repeated run"):
            compare(self.win, self.linux)
        self.linux[2][0].write_text('{"cases": {}, "cases": {}}', encoding="utf8")
        with self.assertRaisesRegex(ValueError, "duplicate key"):
            compare(self.win, self.linux)


if __name__ == "__main__":
    unittest.main()
