import hashlib
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xrt_progress as progress
from check_xrt_bench import WORKLOAD_VERSION


class ProgressTests(unittest.TestCase):
    @patch("check_xrt_progress.subprocess.run")
    def test_trial_inventory_checks_exact_blob_and_digest(self, run):
        raw = b'{"revision":"example","products":{}}\n'
        trial = {"bindingsRevision": "a" * 40, "declarationsSha256": hashlib.sha256(raw).hexdigest()}
        run.return_value.returncode = 0
        run.return_value.stdout = raw
        self.assertEqual(progress.trial_inventory(trial), {"revision": "example", "products": {}})
        run.assert_called_once_with(
            ["git", "cat-file", "blob", "a" * 40 + ":dev/extlibs/xrt-integration/declarations.json"],
            cwd=progress.ROOT, capture_output=True)
        run.return_value.stdout = raw.rstrip()
        with self.assertRaisesRegex(ValueError, "digest mismatch"):
            progress.trial_inventory(trial)
        run.return_value.returncode = 1
        with self.assertRaisesRegex(ValueError, "cannot read trial"):
            progress.trial_inventory(trial)

    @patch("check_xrt_progress.subprocess.run")
    def test_trial_inventory_requires_both_pins(self, run):
        for revision, digest in (("HEAD", "b" * 64), ("a" * 40, None), ("a" * 40, "b" * 63)):
            with self.subTest(revision=revision, digest=digest), self.assertRaisesRegex(ValueError, "trial needs"):
                progress.trial_inventory({"bindingsRevision": revision, "declarationsSha256": digest})
        run.assert_not_called()

    def test_source_count_is_independent_of_installed_programs(self):
        doc = "主线范例清单共有 3 个独立程序。\r\n历史记录里共有 3 个独立程序。\r\n"
        updated = progress.refresh_catalog(doc, 5)
        self.assertEqual(updated, doc.replace("3", "5", 1))
        self.assertEqual(progress.refresh_catalog(updated, 5), updated)
        for bad in ("", doc * 2, doc.replace("3", "unknown"), doc + "主线范例清单共有 "):
            with self.subTest(bad=bad), self.assertRaisesRegex(ValueError, "catalog count"):
                progress.refresh_catalog(bad, 5)

    def test_reviewed_sources_include_hosted_mqtt_but_skip_helpers(self):
        with TemporaryDirectory() as name:
            root = Path(name)
            for item in ("p/examples/sub/run.xl", "p/examples/helper.xl", "xmqtt/examples/wire.xl",
                         "xmqtt/hosted/examples/ws.xl"):
                path = root / item
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            lessons = {"p": {"sub/run": ""}, "xmqtt": {"wire": "ok", "ws": "ok"}}
            packages = {"p": {}, "xmqtt": {}}
            self.assertEqual(progress.catalog_size(root, packages, lessons), 3)
            with self.assertRaisesRegex(ValueError, "package list"):
                progress.catalog_size(root, {"p": {}}, lessons)
            (root / "xmqtt/examples/ws.xl").touch()
            with self.assertRaisesRegex(ValueError, "ambiguous example source"):
                progress.catalog_size(root, packages, lessons)
            (root / "p/examples/sub/run.xl").unlink()
            with self.assertRaisesRegex(ValueError, "p/sub/run"):
                progress.catalog_size(root, packages, lessons)

    def test_find_current_benchmark_among_older_receipts(self):
        name = "xrt-bench-901-routes-20261229.json"
        doc = ("[旧结果](../dev/release-materials/provenance/xrt-bench-900.json)\n"
               f"[总表性能记录](../dev/release-materials/provenance/{name})\n")
        self.assertEqual(progress.linked_benchmark(doc), progress.ROOT / "dev/release-materials/provenance" / name)

    def test_invalid_or_ambiguous_benchmark_links(self):
        link = "[总表性能记录](../dev/release-materials/provenance/xrt-bench-test.json)"
        for text in ("", link * 2, link.replace("xrt-bench-", "../xrt-bench-"),
                     link.replace("xrt-bench-", "xrt-stage-"), link + link.replace("test.json", "test.txt")):
            with self.subTest(text=text), self.assertRaisesRegex(ValueError, "receipt link"):
                progress.linked_benchmark(text)

    def test_versioned_session_workloads_require_both_linkages(self):
        legacy = progress.benchmark_workloads({})
        current = progress.benchmark_workloads({"workloadVersion": 2})
        self.assertEqual(current - legacy, {f"xllm-session/{mode}/{key}"
                                            for mode in ("static", "dynamic")
                                            for key in ("stateBuffer", "configReset")})
        self.assertFalse(legacy - current)

    def test_provider_is_resident_and_server_uses_both_linkages(self):
        previous = progress.benchmark_workloads({"workloadVersion": 2})
        current = progress.benchmark_workloads({"workloadVersion": 3})
        self.assertEqual(current - previous, {"xacme/resident/index", "xacme/resident/missing",
                                               "xhttp-server/static/status", "xhttp-server/dynamic/status"})
        self.assertFalse(previous - current)
        self.assertEqual(len(current), 166)

    def test_query_readers_require_both_linkages(self):
        old = progress.benchmark_workloads({"workloadVersion": 3})
        current = progress.benchmark_workloads({"workloadVersion": 4})
        names = ("flags_text", "flags", "reader_new", "reader_seek", "reader_refill")
        self.assertEqual(current, old | {f"xhttp/{mode}/{name}" for mode in ("static", "dynamic") for name in names})
        self.assertEqual(len(current), 176)

    def test_websocket_selection_counts_every_driver_in_both_modes(self):
        old = progress.benchmark_workloads({"workloadVersion": 4})
        current = progress.benchmark_workloads({"workloadVersion": 5})
        expected = {f"{package}/{mode}/{scenario}"
                    for package in ("xws-client", "xws-server") for mode in ("static", "dynamic")
                    for scenario in ("protocol", "protocol_copy")}
        expected.update(f"xws-server/{mode}/{scenario}" for mode in ("static", "dynamic")
                        for scenario in ("present", "inspect", "snapshot"))
        self.assertEqual(current - old, expected)
        self.assertFalse(old - current)
        self.assertEqual(len(current), 190)

    def test_query_snapshot_comparisons_add_both_linkages(self):
        old = progress.benchmark_workloads({"workloadVersion": 5})
        current = progress.benchmark_workloads({"workloadVersion": 6})
        self.assertEqual(current - old, {
            f"xhttp/{mode}/{case}" for mode in ("static", "dynamic")
            for case in ("reader_match", "reader_match_bytes")
        })
        self.assertEqual(len(current), 194)

    def test_scoped_clients_add_four_paired_scenarios(self):
        old = progress.benchmark_workloads({"workloadVersion": 6})
        current = progress.benchmark_workloads({"workloadVersion": 7})
        self.assertEqual(current - old, {
            f"xhttp-client/{mode}/{case}" for mode in ("static", "dynamic")
            for case in ("scoped", "scoped-tls")
        })
        self.assertEqual(len(current), 198)

    def test_scheduler_workloads_include_both_linkages(self):
        previous = progress.benchmark_workloads({"workloadVersion": 7})
        current = progress.benchmark_workloads({"workloadVersion": 8})
        self.assertEqual(current - previous, {
            f"xcron/{mode}/scheduler_{case}" for mode in ("static", "dynamic")
            for case in ("open", "named", "saved", "idle")
        })
        self.assertTrue(previous < current)
        self.assertEqual(len(current), 206)

    def test_prepared_callback_cost_includes_setup_and_reuse(self):
        previous = progress.benchmark_workloads({"workloadVersion": 8})
        current = progress.benchmark_workloads({"workloadVersion": 9})
        self.assertEqual(current - previous, {
            f"xcron/{mode}/scheduler_{case}" for mode in ("static", "dynamic")
            for case in ("prepared", "prepare_each")
        })
        self.assertTrue(previous < current)
        self.assertEqual(len(current), 210)

    def test_route_program_requires_static_and_dynamic_pairs(self):
        previous = progress.benchmark_workloads({"workloadVersion": 9})
        current = progress.benchmark_workloads({"workloadVersion": 10})
        names = ("lifecycle", "validate", "miss", "lookup", "probe", "capture",
                 "matches", "visit", "dispatch", "methods", "template", "invalid",
                 "compare-methods", "named", "nested", "copied")
        self.assertEqual(current - previous, {f"xhttp-server/{mode}/{name}"
                                              for mode in ("static", "dynamic") for name in names})
        self.assertTrue(previous < current)
        self.assertEqual(len(current), 242)

    def test_snapshot_searches_require_both_linkages(self):
        previous = progress.benchmark_workloads({"workloadVersion": 10})
        current = progress.benchmark_workloads({"workloadVersion": 11})
        self.assertEqual(current - previous, {
            f"xhttp/{mode}/{case}" for mode in ("static", "dynamic")
            for case in ("reader_index", "reader_value")
        })
        self.assertTrue(previous < current)
        self.assertEqual(len(current), 246)

    def test_snapshot_indexed_reads_require_both_linkages(self):
        previous = progress.benchmark_workloads({"workloadVersion": 11})
        current = progress.benchmark_workloads({"workloadVersion": 12})
        self.assertEqual(current - previous, {
            f"xhttp/{mode}/{case}" for mode in ("static", "dynamic")
            for case in ("reader_flags", "reader_at")
        })
        self.assertTrue(previous < current)
        self.assertEqual(len(current), 250)

    def test_subagent_reads_require_both_linkages(self):
        previous = progress.benchmark_workloads({"workloadVersion": 12})
        current = progress.benchmark_workloads({"workloadVersion": 13})
        self.assertEqual(current - previous, {
            f"xwork/{mode}/subagent-{kind}" for mode in ("static", "dynamic")
            for kind in ("row", "policy", "literal", "reuse")
        })
        self.assertTrue(previous < current)
        self.assertEqual(len(current), 258)

    def test_scoped_router_adds_only_two_linkage_cases(self):
        previous = progress.benchmark_workloads({"workloadVersion": 13})
        current = progress.benchmark_workloads({"workloadVersion": 14})
        self.assertEqual(current - previous, {"xhttp-server/static/scoped", "xhttp-server/dynamic/scoped"})
        self.assertTrue(previous < current)
        self.assertEqual(len(current), 260)

    def test_mail_and_mqtt_buffer_scenarios_are_separate_in_both_linkages(self):
        before = progress.benchmark_workloads({"workloadVersion": 14})
        current = progress.benchmark_workloads({"workloadVersion": 15})
        self.assertEqual(len(current), 266)
        self.assertEqual(current - before, {
            f"{package}/{mode}/{case}" for mode in ("static", "dynamic")
            for package, case in (("xmail", "header-into"), ("xmqtt", "prefix_range"), ("xmqtt", "prefix_into"))})

    def test_route_parameter_copy_measures_both_linkages(self):
        before = progress.benchmark_workloads({"workloadVersion": 16})
        current = progress.benchmark_workloads({"workloadVersion": 17})
        self.assertEqual(len(current), 270)
        self.assertEqual(current - before, {"xhttp-server/static/into", "xhttp-server/dynamic/into"})

    def test_raw_part_body_requires_two_more_measurements(self):
        before = progress.benchmark_workloads({"workloadVersion": 15})
        current = progress.benchmark_workloads({"workloadVersion": 16})
        self.assertEqual(len(current), 268)
        self.assertEqual(current - before, {"xmail/static/part-into", "xmail/dynamic/part-into"})

    def test_invalid_workload_versions(self):
        for version in (0, -1, WORKLOAD_VERSION + 1, False, True, "2", None):
            with self.subTest(version=version), self.assertRaisesRegex(ValueError, "workload version"):
                progress.benchmark_workloads({"workloadVersion": version})

    def setUp(self):
        evidence = {"proof/stage/report.json": "a" * 64}
        self.inv = dict(revision="rev", products={"p": dict(uniqueNames=dict(functions=3))})
        self.trial = dict(revision="rev", evidenceSha256=evidence, installedExamples={"p": dict(programs=2, support=1)},
                          tree=dict(guide=dict(programs=2, support=1)), checkedFiles=3)
        self.bench = dict(revision="rev", evidenceSha256=evidence.copy(), scenarios=2,
                          warmResults={"p/static/f": [[1, 0, 0], [9, 0, 0]], "p/dynamic/f": [[1, 0, 0], [1, 0, 1]]},
                          perPackage={"p": dict(all=2, same=1, extra=1)}, allocationMedians=dict(all=2, same=1, extra=1))
        self.workloads = set(self.bench["warmResults"])
        self.row = "| 1 | [p](../lib/bindings/p/README.md) | x | 1 | 1 | 0/1 | old | comment |\r\n"
        self.doc = "before\r\n" + progress.HEADER + "\r\n| --- |\r\n" + self.row + "\r\nafter\r\n"

    def rows(self):
        return progress.table_rows(self.inv, self.trial, self.bench, self.workloads)

    def set_pairs(self):
        self.bench.update(workloadVersion=12, pairs=7, warm=128)
        record = {"pair": 2, "c": [0, 0], "xlang": [0, 128]}
        diff = {"p/dynamic/f": {"warm": [record]}}
        self.bench["allocationPairs"] = dict(scenarios=2, pairs=7, warm=128, allColdMatch=2,
                                             allWarmMatch=1, allMatch=1, differences=diff)
        return self.bench["allocationPairs"]

    def test_stage_can_be_recovered_from_the_exact_archived_trial(self):
        self.trial.update(archive=r"D:\evidence\trial1\kit.zip", evidenceRoot="D:/evidence",
                          evidenceSha256={"trial1/report.json": "a" * 64, "trial2/report.json": "b" * 64})
        self.assertEqual(progress.stage_hash(self.trial), "a" * 64)
        self.assertEqual(progress.table_rows(self.inv, self.trial, self.bench, self.workloads)["p"], (3, 2, "1/2"))
        self.trial["evidenceSha256"]["other/stage/report.json"] = "a" * 64
        self.assertEqual(progress.stage_hash(self.trial), "a" * 64)
        self.trial["evidenceSha256"]["other/stage/report.json"] = "b" * 64
        with self.assertRaisesRegex(ValueError, "ambiguous stage"):
            progress.stage_hash(self.trial)

    def test_numbered_stage_must_identify_one_matching_installation(self):
        self.trial["evidenceSha256"] = {"proof/stage2/report.json": "a" * 64}
        self.assertEqual(self.rows()["p"], (3, 2, "1/2"))
        self.bench["evidenceSha256"] = {"proof/stage2/report.json": "b" * 64}
        with self.assertRaisesRegex(ValueError, "mixed XRT"):
            self.rows()
        self.trial["evidenceSha256"]["proof/stage1/report.json"] = "a" * 64
        with self.assertRaisesRegex(ValueError, "ambiguous stage"):
            progress.stage_hash(self.trial)
        for name in ("stage2-old", "restage2", "stage0", "stage02", "stage2/extra"):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "stage receipt"):
                progress.stage_hash({"evidenceSha256": {f"proof/{name}/report.json": "a" * 64}})

    def test_stage_disallows_unrelated_reports_and_multiple_staged_copies(self):
        for archive in ("D:/elsewhere/trial1/kit.zip", "D:/evidence/other/kit.zip",
                        "D:/evidence/trial1/../trial1/kit.zip"):
            with self.subTest(archive=archive), self.assertRaisesRegex(ValueError, "stage receipt"):
                progress.stage_hash(dict(self.trial, archive=archive, evidenceRoot="D:/evidence",
                                         evidenceSha256={"trial1/report.json": "a" * 64}))
        self.trial["evidenceSha256"]["duplicate/stage/report.json"] = "a" * 64
        with self.assertRaisesRegex(ValueError, "ambiguous stage"):
            progress.stage_hash(self.trial)

    def test_refresh_summary_counts_distinct_workloads_not_pairs(self):
        proof = self.set_pairs()
        proof["differences"]["p/static/f"] = {"cold": [{"pair": 7, "c": [0, 0], "xlang": [1, 0]}]}
        proof.update(allColdMatch=1, allMatch=0)
        self.rows()
        doc = "按热调用中位数统计为 2/3，要求每对首次和热调用均一致时为 1/3。\r\n历史结果 2/3"
        self.assertEqual(progress.refresh_summary(doc, self.bench),
                         "按热调用中位数统计为 1/2，要求每对首次和热调用均一致时为 0/2。\r\n历史结果 2/3")
        for bad in ("", doc * 2, doc.replace("2/3", "?")):
            with self.assertRaisesRegex(ValueError, "summary"):
                progress.refresh_summary(bad, self.bench)

    def test_pair_details_are_required_on_current_receipts(self):
        for field, value in (("pairs", 6), ("warm", 127), ("allMatch", True), ("allWarmMatch", 2),
                             ("differences", {}), ("differences", {"wrong": {}})):
            proof = self.set_pairs()
            proof[field] = value
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, "pair"):
                self.rows()
        proof = self.set_pairs()
        del proof["differences"]
        with self.assertRaisesRegex(ValueError, "missing pair"):
            self.rows()
        del self.bench["allocationPairs"]
        with self.assertRaisesRegex(ValueError, "missing pair"):
            self.rows()
        self.bench["allocationPairs"] = proof
        self.bench["workloadVersion"] = 9
        self.rows()

    def test_pair_records_check_both_counters_and_phase(self):
        for patch in ({"pair": 0}, {"pair": 8}, {"pair": True}, {"c": [0, 128]},
                      {"xlang": [0, -1]}, {"xlang": [0, False]}, {"c": [0]}):
            proof = self.set_pairs()
            proof["differences"]["p/dynamic/f"]["warm"][0].update(patch)
            with self.subTest(patch=patch), self.assertRaisesRegex(ValueError, "pair"):
                self.rows()
        proof = self.set_pairs()
        phases = proof["differences"]["p/dynamic/f"]
        phases["warm"] *= 2
        with self.assertRaisesRegex(ValueError, "index"):
            self.rows()
        phases["cold"] = phases.pop("warm")[:1]
        proof.update(allColdMatch=1, allWarmMatch=2)
        with self.assertRaisesRegex(ValueError, "warm difference"):
            self.rows()

    def test_same_stage_with_different_compiler(self):
        self.trial["toolchain"] = {"xl.exe": "a", "xl.dll": "c"}
        self.bench["toolchain"] = {"xl.exe": "a"}
        self.rows()
        self.bench["toolchain"]["xl.exe"] = "b"
        with self.assertRaisesRegex(ValueError, "toolchain"):
            self.rows()

    def test_only_replaces_numbers_and_preserves_line_endings(self):
        rows = self.rows()
        self.assertEqual(rows, {"p": (3, 2, "1/2")})
        changed = progress.refresh(self.doc, rows)
        self.assertEqual(changed, self.doc.replace("| 1 | 1 | 0/1 |", "| 3 | 2 | 1/2 |"))
        self.assertEqual(progress.refresh(changed, rows), changed)

    def test_mixed_installation_or_revision(self):
        self.trial["revision"] = "old"
        with self.assertRaisesRegex(ValueError, "mixed"):
            self.rows()
        self.trial["revision"] = "rev"
        self.bench["evidenceSha256"]["proof/stage/report.json"] = "b" * 64
        with self.assertRaisesRegex(ValueError, "mixed"):
            self.rows()

    def test_missing_workload_and_malformed_measurements(self):
        pair = self.bench["warmResults"].pop("p/static/f")
        with self.assertRaisesRegex(ValueError, "workload"):
            self.rows()
        self.bench["warmResults"]["p/static/f"] = pair
        for bad in (False, -1, float("nan")):
            pair[1][2] = bad
            with self.assertRaisesRegex(ValueError, "measurements"):
                self.rows()

    def test_bad_totals_and_companions(self):
        self.bench["perPackage"]["p"]["same"] = 2
        with self.assertRaisesRegex(ValueError, "allocation"):
            self.rows()
        self.trial["checkedFiles"] = 2
        with self.assertRaisesRegex(ValueError, "file count"):
            self.rows()

    def test_ambiguous_table_or_different_link(self):
        for text in (self.doc * 2, self.doc.replace(self.row, self.row * 2),
                     self.doc.replace(self.row, ""), self.doc.replace("/p/", "/x/")):
            with self.assertRaises(ValueError):
                progress.refresh(text, self.rows())


if __name__ == "__main__":
    unittest.main()
