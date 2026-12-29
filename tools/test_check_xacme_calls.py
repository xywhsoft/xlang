"""Unit tests for isolated XACME host profiles. No compiler or network required."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xacme_calls as calls


class AcmeProfiles(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()

    def test_keep_distinct_registry_programs(self):
        paths = {calls.case_folder(self.root, k) for k in calls.PROGRAMS}
        self.assertEqual(len(paths), len(calls.PROGRAMS))
        self.assertIn(self.root / "cases/examples/registry", paths)
        self.assertIn(self.root / "cases/test/registry", paths)

    def test_all_resident_lessons_have_expected_output(self):
        examples = calls.SOURCE_PACKAGE / "examples"
        self.assertEqual({k for k in calls.PROGRAMS if k.startswith("examples/")},
                         {f"examples/{p.name}" for p in examples.glob("*.xl")})
        self.assertEqual(calls.PROGRAMS[calls.READ_ACCOUNT], "Account PEM bytes:  8")

    def test_reader_only_measures_the_prepared_store_and_cleans_up(self):
        base = {"GCOV_PREFIX": "counters", "GCOV_PREFIX_STRIP": "100"}
        stores = []

        def simulate(folder, tag, args, timeout, *, env, cwd=None):
            store = Path(env["XACME_STORE_ROOT"])
            self.assertTrue(store.is_dir() and store.is_relative_to(self.root))
            self.assertEqual(env["XACME_DIRECTORY"], "https://ca.example.test/directory")
            if tag == "setup":
                self.assertFalse(any(k.startswith("GCOV_") for k in env))
                self.assertEqual(cwd, store.parent)
                self.assertEqual(args[:2], ["xl", "run"])
                stores.append(store)
                return
            self.assertEqual(store, stores[-1])
            self.assertEqual(env["GCOV_PREFIX"], "counters")
            (folder / (tag + ".out")).write_text(calls.PROGRAMS[calls.READ_ACCOUNT], encoding="utf8")
            (folder / (tag + ".err")).write_bytes(b"")

        with patch.object(calls, "command", side_effect=simulate):
            calls.run_account(self.root, "profiled", ["reader"], 10,
                              calls.PROGRAMS[calls.READ_ACCOUNT], "xl", base)
            self.assertFalse(stores[-1].parent.exists())
            with self.assertRaisesRegex(ValueError, "unexpected program output"):
                calls.run_account(self.root, "profiled", ["reader"], 10, "wrong", "xl", base)
            self.assertFalse(stores[-1].parent.exists())
        self.assertEqual(len(set(stores)), 2)
        self.assertNotIn("XACME_STORE_ROOT", base)

    def test_compact_profiles_omit_binaries_and_check_outputs_and_counters(self):
        programs = {calls.READ_ACCOUNT: "ready"}
        original = {"programs": programs}
        folder = self.root / "report"
        folder.mkdir()
        calls.save(folder / "inputs.json", original)
        calls.save(self.root / "api-map.json", {"functions": {"load": {}}, "upstreamRevision": "rev"})
        files = {}
        for p in calls.profile_files(self.root, programs):
            p.parent.mkdir(exist_ok=True, parents=True)
            p.write_bytes(b"ready" if p.suffix == ".out" else b"")
            files[p.relative_to(self.root).as_posix()] = calls.digest(p)
        (self.root / "program.exe").write_bytes(b"not a record")
        rows = {calls.READ_ACCOUNT: {"load": 1}}
        result = dict(artifacts=files, cases=rows, summary=calls.summarize(rows, {"load"}),
                      revision="rev", inputsSha256=calls.digest(folder / "inputs.json"))
        archive = folder / "records.zip"
        calls.pack_profiles(self.root, archive, programs, result)
        with calls.ZipFile(archive) as records:
            self.assertEqual(set(records.namelist()), set(files) | {"verified.json"})
        args = (folder, original, result, 1, self.root)
        with patch.object(calls, "counters", return_value={"load": 1}) as counters:
            calls.verify_profiles(*args)
            counters.assert_called_once()
            counters.return_value = {"load": 0}
            with self.assertRaisesRegex(ValueError, "counters changed"):
                calls.verify_profiles(*args)
        with self.assertRaisesRegex(ValueError, "revision changed"):
            calls.verify_profiles(folder, original, dict(result, revision="different"), 1, self.root)
        changed = dict(result, scope="different")
        with self.assertRaisesRegex(ValueError, "receipt changed"):
            calls.verify_profiles(folder, original, changed, 1, self.root)
        with calls.ZipFile(archive, "a") as records:
            records.writestr("../outside", "unexpected")
        with self.assertRaisesRegex(ValueError, "archive or input"):
            calls.verify_profiles(*args)
        result["recordsSha256"] = calls.digest(archive)
        with self.assertRaisesRegex(ValueError, "unexpected or missing"):
            calls.verify_profiles(*args)
        self.assertFalse((self.root / "outside").exists())
        self.assertFalse(list(self.root.glob("xacme-read-*")))

    def test_cancel_build_leaves_no_partial_report_or_workspace(self):
        out = self.root / "results"
        xl = self.root / "bin/xl"
        package = xl.parent / "extlibs/xacme"
        package.mkdir(parents=True)
        with patch.object(calls, "stage_toolchain"), \
                patch.object(calls, "build_runtime", side_effect=KeyboardInterrupt):
            with self.assertRaises(KeyboardInterrupt):
                calls.measure(xl, self.root / "include", out, 1, {}, None)
        self.assertFalse(out.exists())
        self.assertFalse(list(self.root.glob("xacme-build-*")))
        self.assertTrue(package.is_dir())

    def test_runtime_object_names_are_unique(self):
        selected = calls.sources()
        self.assertEqual(selected.count(calls.RESIDENT), 1)
        self.assertEqual(len({Path(k).stem for k in selected}), len(selected))
        for path in selected:
            self.assertTrue((calls.ROOT / path).is_file(), path)

    def test_store_version_comparisons_link_value_equality(self):
        # The generated store contract uses xl6ValueEqualV1 for dynamic values.
        self.assertIn("src/runtime/xl6_value_equal.c", calls.sources())

    def test_module_uses_staged_provider_header(self):
        sdk = self.root / "include"
        package = self.root / "runtime copy/extlibs/xacme"
        self.assertEqual(calls.module_flags(sdk, package),
                         [*calls.compiler_flags(sdk), "-I", str(package / "include")])

    def test_kept_module_must_belong_to_this_compiler(self):
        path = self.root / "tmp" / "with space"
        path.mkdir(parents=True)
        (path / "module.c").write_bytes(b"entry")
        log = "temporary files kept: " + str(path)
        self.assertEqual(calls.generated_source(self.root, "", log), path / "module.c")
        with self.assertRaisesRegex(ValueError, "outside"):
            calls.generated_source(self.root / "different", log, "")
        with self.assertRaisesRegex(ValueError, "expected one"):
            calls.generated_source(self.root, log, log)

    def test_empty_missing_and_unknown_counters(self):
        (self.root / "raw").mkdir()
        args = ({}, self.root, self.root, {"xrtAcmeOne"}, 5)
        with self.assertRaisesRegex(ValueError, "unexpected profile"):
            calls.counters(*args)
        (self.root / "raw/xl6_xacme.gcda").touch()
        with patch.object(calls, "collect_hits", return_value={"xacme": {"calls": {"other": 1}}}):
            with self.assertRaisesRegex(ValueError, "API map"):
                calls.counters(*args)
        with patch.object(calls, "collect_hits", return_value={"xacme": {"calls": {"other": 1, "xrtAcmeOne": 0}}}):
            self.assertEqual(calls.counters(*args), {"xrtAcmeOne": 0})
        (self.root / "raw/foreign.gcda").touch()
        with self.assertRaisesRegex(ValueError, "unexpected profile"):
            calls.counters(*args)

    def test_only_endpoints_from_the_current_loopback_service(self):
        ca = self.root / "ca.pem"
        ca.write_bytes(b"fixture")
        info = dict(acme=8123, chall=8124, dns=8125, ca_pem=str(ca), directory="https://127.0.0.1:8123/dir")
        key = self.root / "rollover.pem"
        env = calls.flow_environment({"GCOV_PREFIX": "raw"}, info, self.root, key)
        self.assertEqual(env["XACME_MOCK_CHALL"], "http://127.0.0.1:8124")
        self.assertEqual(env["XACME_MOCK_RESOLVER"], "127.0.0.1:8125")
        self.assertEqual(env["XACME_MOCK_DIRECTORY"], info["directory"])
        self.assertEqual(env["GCOV_PREFIX"], "raw")
        for bad in (dict(acme=0), dict(chall=True), dict(dns=65536), dict(ca_pem=__file__),
                    dict(directory="https://example.test:8123/dir"), dict(directory="https://127.0.0.1:9999/dir")):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                calls.flow_environment({}, info | bad, self.root, key)

    def test_flow_is_opt_in(self):
        self.assertNotIn(calls.FLOW, calls.PROGRAMS)
        self.assertTrue((calls.SOURCE_PACKAGE / calls.FLOW).is_file())
        self.assertTrue(calls.DNS.is_file())
        self.assertTrue(calls.DNS.with_name("test_numeric_arg.h").is_file())

    def test_distinguish_no_hits_from_incomplete_data(self):
        result = calls.summarize({"first": {"a": 2, "b": 0}, "second": {"a": 1, "b": 0}}, {"a", "b"})
        self.assertEqual(result["declared"], 2)
        self.assertEqual(result["observed"], 1)
        self.assertEqual(result["hits"], {"a": {"first": 2, "second": 1}})
        self.assertEqual(result["zero"], ["b"])
        for row in ({"a": 1}, {"a": 1, "b": -1}, {"a": True, "b": 0}):
            with self.subTest(row=row), self.assertRaises(ValueError):
                calls.summarize({"first": row}, {"a", "b"})

    def test_reject_diagnostics_and_unexpected_output(self):
        (self.root / "normal.out").write_bytes(b"ok\r\n")
        (self.root / "normal.err").write_bytes(b"")
        self.assertEqual(calls.output(self.root / "normal", "ok"), "ok")
        with self.assertRaises(ValueError):
            calls.output(self.root / "normal", "wrong")
        (self.root / "normal.err").write_bytes(b"warning")
        with self.assertRaises(ValueError):
            calls.output(self.root / "normal", "ok")

    def test_profile_has_no_external_store_or_package_overrides(self):
        with patch.dict(calls.os.environ, {"XACME_STORE_ROOT": "test", "GCOV_PREFIX": "old",
                                          "XLANG_PACKAGE_PATH": "elsewhere", "PATH": "toolchain"}, clear=True):
            self.assertEqual(calls.environment(), {"PATH": "toolchain"})


if __name__ == "__main__":
    unittest.main()
