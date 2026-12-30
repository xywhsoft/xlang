"""Exercise the XRT paired workload index and the result verifier without a compiler."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xhttp_server_bench as driver
import check_xrt_bench as bench


class PairedBenchTests(unittest.TestCase):
    def setUp(self):
        work = TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name).resolve()

    def test_related_cases_use_real_rows_in_the_same_build_and_linkage(self):
        cases = {"xhttp/static/reader_new": {}, "xhttp/dynamic/reader_seek": {},
                 "xhttp/static/reader_seek": {}, "xhttp/dynamic/snapshot": {},
                 "xhttp-client/dynamic/open": {}, "xhttp-client/static/scoped": {}}
        result = bench.related_cases(cases)
        self.assertEqual(set(result), {"xhttp/static/reader_new"})
        self.assertEqual(result["xhttp/static/reader_new"]["key"], "xhttp/static/reader_seek")
        self.assertIn("seek", result["xhttp/static/reader_new"]["note"])
        self.assertEqual(bench.related_cases({"xhttp/static/reader_new": {}}), {})
        self.assertEqual(bench.related_cases({"xhttp/static/direct/old": {}, "xhttp/static/match": {}}), {})

    def test_follow_measured_alternatives_without_losing_scope(self):
        for mode in ("dynamic", "static"):
            for package, names in [("xwork", ("subagent-row", "subagent-reuse", "subagent-policy")),
                                   ("xhttp-server", ("visit", "nested", "named"))]:
                keys = [f"{package}/{mode}/{name}" for name in names]
                links = bench.related_cases(dict.fromkeys(keys))
                self.assertEqual(links[keys[0]]["key"], keys[1])
                self.assertEqual(links[keys[1]]["key"], keys[2])
                self.assertNotIn(keys[2], links)
                self.assertEqual(bench.related_cases(dict.fromkeys(keys[::2])), {})

    def test_related_measurements_have_no_cycles(self):
        for package, comparisons in bench.RELATED.items():
            for start in comparisons:
                seen = set()
                name = start
                while name in comparisons:
                    self.assertNotIn(name, seen, (package, start))
                    seen.add(name)
                    name = comparisons[name][0]

    def test_related_targets_belong_to_a_measured_program(self):
        for name, comparisons in bench.RELATED.items():
            available = {case for program in bench.CASES[name].programs() for case in program.scenarios}
            for source, (target, reason) in comparisons.items():
                with self.subTest(name=name, source=source):
                    self.assertIn(source, available)
                    self.assertIn(target, available)
                    self.assertNotEqual(source, target)
                    self.assertTrue(reason.strip())

    @unittest.skipUnless(shutil.which("node"), "Node.js is required to parse the report script")
    def test_offline_report_script_parses(self):
        path = self.root / "offline.html"
        sample = dict(benchmarkSha256="a" * 64, differences={})
        bench.write_html(path, dict(packages={}, pairs=1, warm=8), sample)
        script = path.read_text(encoding="utf8").split("<script>")[1].split("</script>")[0]
        result = subprocess.run(["node", "--check"], input=script, text=True,
                                encoding="utf8", capture_output=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_only_reported_alternatives_are_embedded(self):
        for names in (["direct", "match"], ["direct"]):
            result = dict(pairs=1, warm=8, packages={"xhttp": {"dynamic": {
                "scenarios": {name: {"measurements": {}} for name in names}}}})
            path = self.root / f"compare-{len(names)}.html"
            bench.write_html(path, result, dict(benchmarkSha256="a" * 64, differences={}))
            html = path.read_text(encoding="utf8")
            data = json.loads(html.split('<script id="data" type="application/json">')[1].split("</script>")[0])
            if "match" in names:
                self.assertEqual(data["related"]["xhttp/dynamic/direct"]["key"], "xhttp/dynamic/match")
            else:
                self.assertNotIn("related", data)

    def test_phase_filters_keep_paired_differences_separate(self):
        path = self.root / "both.html"
        cases = {name: {"measurements": {}} for name in ("same", "first", "later", "both")}
        result = dict(pairs=3, warm=7, packages={"example": {"static": {"scenarios": cases}}})
        pair = dict(pair=1, c=[7, 0], xlang=[7, 1])
        differences = {
            "example/static/first": {"cold": [pair]},
            "example/static/later": {"warm": [pair]},
            "example/static/both": {"cold": [pair], "warm": [pair]},
        }
        proof = dict(bench.allocation_report(result, {"example/static/same": {}, **differences}),
                     benchmarkSha256="b" * 64)
        self.assertEqual((proof["allMatch"], proof["allColdMatch"], proof["allWarmMatch"]), (1, 2, 2))
        bench.write_html(path, result, proof)
        html = path.read_text(encoding="utf8")
        for pattern in ("matched", "first", "later", "both"):
            self.assertEqual(html.count(f'data-pattern="{pattern}"'), 1)
            self.assertEqual(html.count(f'<option value="{pattern}"'), 1)
        data = json.loads(html.split('<script id="data" type="application/json">')[1].split("</script>")[0])
        self.assertEqual(data["differences"], differences)
        self.assertEqual(set(data["cases"]) - data["differences"].keys(), {"example/static/same"})

    def test_report_uses_measured_libraries_instead_of_rendering_host(self):
        for system, names in (("Windows", ("xl.exe", "xlc.dll", "xl.dll")),
                              ("Linux", ("xl", "libxlc.so", "libxl.so"))):
            chain = dict(zip((*names, "include/xrt.h"), (c * 64 for c in "abcd")))
            result = dict(pairs=3, warm=7, packages={}, toolchain=chain, extlibsSha256="e" * 64)
            path = self.root / (system + ".html")
            bench.write_html(path, result, dict(benchmarkSha256="f" * 64, differences={}))
            html = path.read_text(encoding="utf8")
            data = json.loads(html.split('<script id="data" type="application/json">')[1].split("</script>")[0])
            self.assertEqual(data["identity"], dict(platform=system, runtime=names[2],
                              sha256={**chain, "extlibs": "e" * 64}))

    def test_unknown_or_partial_build_metadata_stays_private(self):
        chain = {name: "a" * 64 for name in ("xl", "libxl.so", "libxlc.so", "include/xrt.h")}
        for changed in (None, {}, {**chain, "xl.exe": "b" * 64}, {**chain, "xl": "/local/private/path"},
                        {**chain, "/local/private/name": "b" * 64}, {**chain, "libxl.so": None}):
            self.assertIsNone(bench.report_identity(dict(toolchain=changed, extlibsSha256="e" * 64)))
        self.assertIsNone(bench.report_identity(dict(toolchain=chain, extlibsSha256="invalid")))

    def test_html_embeds_verified_counts_without_exposing_input_paths(self):
        path = self.root / "results.html"
        name = "probe</script>示例"
        key = "example/static/" + name
        values = {"cold": {"xlang": {"medianAllocations": 0}}, "warm": {"c": {"medianAllocations": 1}}}
        case = dict(measurements=values, reportSha256="ignored")
        run = dict(scenarios={name: case}, inputs="/local/private/path")
        result = dict(pairs=3, warm=7, packages={"example": {"static": run}})
        diff = {key: {"warm": [dict(pair=2, c=[7, 0], xlang=[8, 0])]}}
        proof = dict(bench.allocation_report(result, diff), benchmarkSha256="a" * 64)
        bench.write_html(path, result, proof)
        html = path.read_text(encoding="utf8")
        self.assertNotIn("/local/private/path", html)
        self.assertNotIn("probe</script>", html)
        data = json.loads(html.split('<script id="data" type="application/json">')[1].split("</script>")[0])
        self.assertEqual(data, dict(cases={key: values}, differences=diff, pairs=3, warm=7,
                                    version=1, sha256="a" * 64))
        with self.assertRaises(FileExistsError):
            bench.write_html(path, result, proof)

    def test_catalog_and_both_linkages(self):
        chosen = bench.selection(None, "both")
        self.assertEqual(len(bench.CASES), 25)
        self.assertEqual(len(chosen), 49)
        for name, case in bench.CASES.items():
            modes = {mode for key, mode in chosen if key == name}
            self.assertEqual(modes, {"resident"} if name == "xacme" else {"static", "dynamic"})
            seen = set()
            for program in case.programs():
                self.assertTrue(program.scenarios)
                self.assertEqual(len(program.scenarios), len(set(program.scenarios)))
                self.assertFalse(seen.intersection(program.scenarios))
                seen.update(program.scenarios)
                self.assertNotIn(name, program.dependencies)
                self.assertTrue(set(program.dependencies) <= bench.CASES.keys())
                root = bench.BINDINGS / name / "bench"
                for file in (program.source + ".xl", program.reference + ".c"):
                    self.assertTrue((root / file).is_file(), (name, file))

    def test_connection_relay_preserves_earlier_programs_and_matching_slot_state(self):
        import check_xhttp_server_bench as driver

        previous = bench.workload_catalog(17)
        current = bench.workload_catalog(18)
        self.assertEqual({key for key in current if current[key] != previous[key]}, {"xhttp-server"})
        old = previous["xhttp-server"]
        server = current["xhttp-server"]
        self.assertEqual(bench.replace(server, additional=server.additional[:-1]), old)
        relay = server.additional[-1]
        self.assertEqual(relay, bench.Case("relay_workload", driver.WORKLOADS["relay"],
                                          "relay_reference", ("xhttp",)))
        for version in range(1, 18):
            for case in bench.workload_catalog(version)["xhttp-server"].programs():
                self.assertTrue(set(relay.scenarios).isdisjoint(case.scenarios))
        for mode, other in (("static", "dynamic"), ("dynamic", "static")):
            prefix = f"xhttp-server/{mode}/"
            for state in ("publish", "occupied"):
                key, target = prefix + state, prefix + "local-" + state
                partial = {key: {}, f"xhttp-server/{other}/local-{state}": {}}
                self.assertNotIn(key, bench.related_cases(partial))
                partial[target] = {}
                self.assertEqual(bench.related_cases(partial)[key]["key"], target)

    def test_route_parameter_copy_has_a_versioned_reference(self):
        import check_xhttp_server_bench as driver

        previous = bench.workload_catalog(16)
        current = bench.workload_catalog(17)
        self.assertEqual({name for name in current if previous[name] != current[name]}, {"xhttp-server"})
        server, index = current["xhttp-server"].programs()
        old, earlier = previous["xhttp-server"].programs()
        self.assertEqual(bench.replace(server, additional=old.additional), old)
        self.assertEqual(index.scenarios, earlier.scenarios + ("into",))
        self.assertEqual(driver.WORKLOADS["route_copy"], ("copied", "into"))
        for version in range(1, 17):
            for case in bench.workload_catalog(version)["xhttp-server"].programs():
                self.assertNotIn("into", case.scenarios)
        for mode in ("static", "dynamic"):
            prefix = f"xhttp-server/{mode}/"
            keys = {prefix + name: {} for name in index.scenarios}
            self.assertEqual(bench.related_cases(keys)[prefix + "into"]["key"], prefix + "copied")
            del keys[prefix + "copied"]
            self.assertNotIn(prefix + "into", bench.related_cases(keys))

    def test_part_body_copy_preserves_older_mail_benchmarks(self):
        import check_xmail_bench as mail

        previous = bench.workload_catalog(15)
        current = bench.workload_catalog(16)
        self.assertEqual({name for name in current if previous[name] != current[name]}, {"xmail"})
        case = current["xmail"]
        self.assertEqual(case.scenarios, previous["xmail"].scenarios + ("part-into",))
        self.assertIn("part-into", mail.WORKLOADS["message"])
        for version in range(1, 16):
            self.assertNotIn("part-into", bench.workload_catalog(version)["xmail"].scenarios)
        for mode in ("dynamic", "static"):
            prefix = f"xmail/{mode}/"
            links = bench.related_cases({prefix + key: {} for key in case.scenarios})
            self.assertEqual(links[prefix + "part-into"]["key"], prefix + "part-info")
            self.assertNotIn(prefix + "part-into", bench.related_cases({prefix + "part-into": {}}))

    def test_bounded_reads_preserve_older_mail_and_mqtt_workloads(self):
        import check_xmail_bench as mail
        import check_xmqtt_compat_bench as mqtt

        current = bench.workload_catalog(15)
        self.assertEqual(current["xmqtt"].scenarios, mqtt.WORKLOADS["compat"])
        self.assertTrue(set(current["xmail"].scenarios) <= set(mail.WORKLOADS["message"]))
        for name, added in (("xmail", ("header-into",)), ("xmqtt", ("prefix_range", "prefix_into"))):
            case = current[name]
            for version in range(1, 15):
                self.assertEqual(bench.workload_catalog(version)[name].scenarios + added, case.scenarios)
            for mode in ("static", "dynamic"):
                prefix = f"{name}/{mode}/"
                links = bench.related_cases({prefix + key: {} for key in case.scenarios})
                source, target = ("header-into", "header-info") if name == "xmail" else ("prefix_into", "prefix_range")
                self.assertEqual(links[prefix + source]["key"], prefix + target)

    def test_scoped_router_preserves_prior_index_scenarios(self):
        old = bench.workload_catalog(13)
        current = bench.workload_catalog(14)
        self.assertEqual({k for k in current if current[k] != old[k]}, {"xhttp-server"})
        index, = current["xhttp-server"].additional
        self.assertEqual(driver.WORKLOADS["route_scoped"], ("lifecycle", "scoped"))
        self.assertEqual(index.scenarios, old["xhttp-server"].additional[0].scenarios + ("scoped",))
        for version in range(1, 14):
            programs = bench.workload_catalog(version)["xhttp-server"].programs()
            self.assertFalse(any("scoped" in p.scenarios for p in programs))
        for mode in ("static", "dynamic"):
            prefix = f"xhttp-server/{mode}/"
            keys = {prefix + name: {} for name in driver.WORKLOADS["route_scoped"]}
            self.assertEqual(bench.related_cases(keys)[prefix + "lifecycle"]["key"], prefix + "scoped")

    def test_subagent_reads_extend_the_existing_xwork_driver(self):
        from check_xwork_bench import WORKLOADS
        current = bench.workload_catalog(13)["xwork"]
        self.assertEqual(current.scenarios, WORKLOADS["snapshot"] + WORKLOADS["subagent"])
        self.assertEqual(current.additional, ())
        for version in range(1, 13):
            old = bench.workload_catalog(version)["xwork"]
            self.assertEqual(old, bench.Case("workload", WORKLOADS["snapshot"],
                                             dependencies=(*bench.HTTP, "xllm", "xllm-session")))

    def test_websocket_programs_preserve_existing_command_lines(self):
        from check_xws_handshake_bench import WORKLOADS as client
        from check_xws_server_bench import WORKLOADS as server
        current = bench.workload_catalog(5)
        previous = bench.workload_catalog(4)
        self.assertEqual({n for n in current if current[n] != previous[n]}, {"xws-client", "xws-server"})
        for name, scenarios in (("xws-client", client["handshake"]), ("xws-server", server["preview"])):
            main, extra = current[name].programs()
            self.assertEqual(main.scenarios, previous[name].scenarios)
            self.assertEqual(extra.scenarios, scenarios)
            for version in (1, 2, 3, 4):
                self.assertFalse(bench.workload_catalog(version)[name].additional)

    def test_session_reuse_preserves_the_legacy_measurements(self):
        current = bench.workload_catalog(2)
        legacy = bench.workload_catalog(1)
        changed = {k for k in current if current[k] != legacy[k]}
        self.assertEqual(changed, {"xllm-session"})
        self.assertEqual(legacy["xllm-session"].scenarios, ("state", "configOwner"))
        session = current["xllm-session"]
        self.assertEqual(session.scenarios, ("state", "stateBuffer", "configOwner", "configReset"))
        self.assertEqual(session.dependencies, ("xllm",))
        source = bench.BINDINGS / "xllm-session/bench" / (session.source + ".xl")
        program = source.read_text(encoding="utf8")
        for key in session.scenarios:
            self.assertEqual(program.count(f'if name == "{key}" then mode = '), 1)

    def test_query_readers_cover_the_specialist_suite_without_changing_older_reports(self):
        from check_xhttp_query_bench import WORKLOADS
        current = bench.workload_catalog(4)
        latest = bench.workload_catalog(6)
        searches = ("reader_index", "reader_value")
        current_search = bench.workload_catalog(11)
        before_search = bench.workload_catalog(10)
        self.assertEqual({k for k in current_search if current_search[k] != before_search[k]}, {"xhttp"})
        indexed = ("reader_flags", "reader_at")
        current_indexed = bench.workload_catalog(12)
        self.assertEqual({k for k in current_indexed if current_indexed[k] != current_search[k]}, {"xhttp"})
        self.assertEqual(current_search["xhttp"].scenarios + indexed, current_indexed["xhttp"].scenarios)
        self.assertEqual(set(current_indexed["xhttp"].scenarios), set(WORKLOADS["query"]))
        self.assertEqual(latest["xhttp"], before_search["xhttp"])
        self.assertEqual(latest["xhttp"].scenarios + searches, current_search["xhttp"].scenarios)
        previous = bench.workload_catalog(5)
        self.assertEqual({k for k in latest if latest[k] != previous[k]}, {"xhttp"})
        self.assertEqual(previous["xhttp"], current["xhttp"])
        matches = ("reader_match", "reader_match_bytes")
        self.assertEqual(current["xhttp"].scenarios + matches, latest["xhttp"].scenarios)
        previous = bench.workload_catalog(3)
        self.assertEqual({k for k in current if current[k] != previous[k]}, {"xhttp"})
        extra = ("flags_text", "flags", "reader_new", "reader_seek", "reader_refill")
        for version in (1, 2, 3):
            old = bench.workload_catalog(version)["xhttp"]
            self.assertEqual(old.scenarios + extra, current["xhttp"].scenarios)
        query = bench.BINDINGS / "xhttp/bench/query.xl"
        program = query.read_text(encoding="utf8")
        for name in extra + matches + searches + indexed:
            self.assertIn(f'args[3] == "{name}"', program)

    def test_frozen_route_suite_preserves_earlier_server_workloads(self):
        current = bench.workload_catalog(10)
        previous = bench.workload_catalog(9)
        self.assertEqual({k for k in current if current[k] != previous[k]}, {"xhttp-server"})
        self.assertEqual(previous["xhttp-server"].scenarios, current["xhttp-server"].scenarios)
        for version in range(1, 10):
            self.assertFalse(bench.workload_catalog(version)["xhttp-server"].additional)
        server, index = current["xhttp-server"].programs()
        self.assertEqual((index.source, index.reference, index.dependencies),
                         ("index_workload", "index_reference", server.dependencies))
        names = set().union(*(driver.WORKLOADS[k] for k in ("route_input", "route_visit", "index")))
        self.assertEqual(set(index.scenarios), names)
        text = (bench.BINDINGS / "xhttp-server/bench/index_workload.xl").read_text(encoding="utf8")
        for name in index.scenarios:
            self.assertIn(f'name == "{name}"', text)
        for mode in ("static", "dynamic"):
            keys = {f"xhttp-server/{mode}/{name}": {} for name in index.scenarios}
            related = bench.related_cases(keys)
            self.assertEqual(related[f"xhttp-server/{mode}/copied"]["key"], f"xhttp-server/{mode}/named")

    def test_prepared_callback_workloads_leave_prior_programs_unchanged(self):
        earlier = bench.workload_catalog(8)
        current = bench.workload_catalog(9)
        self.assertEqual({k for k in current if current[k] != earlier[k]}, {"xcron"})
        old = earlier["xcron"].programs()
        recent = current["xcron"].programs()
        self.assertEqual([p.source for p in old], ["workload", "schedule_workload"])
        self.assertEqual(old[1:], recent[1:-1])
        added = recent[-1]
        self.assertEqual(added.scenarios, ("scheduler_prepared", "scheduler_prepare_each"))
        self.assertEqual(added.reference, old[-1].reference)
        program = (bench.BINDINGS / "xcron/bench" / (added.source + ".xl")).read_text(encoding="utf8")
        for scenario in added.scenarios:
            self.assertIn(f'arg[3] == "{scenario}"', program)
        self.assertIn("scheduler.addPrepared(rule, action)", program)

    def test_scheduler_reuse_keeps_earlier_calendar_results_replayable(self):
        previous = bench.workload_catalog(7)
        latest = bench.workload_catalog(8)
        self.assertEqual({k for k in latest if latest[k] != previous[k]}, {"xcron"})
        for version in range(1, 8):
            self.assertEqual(bench.workload_catalog(version)["xcron"], bench.Case("workload", ("compile", "match")))
        extra, = latest["xcron"].additional
        self.assertEqual(extra.scenarios, ("scheduler_open", "scheduler_named", "scheduler_saved", "scheduler_idle"))
        source = bench.BINDINGS / "xcron/bench" / (extra.source + ".xl")
        program = source.read_text(encoding="utf8")
        for name in extra.scenarios:
            self.assertIn(f'arg[3] == "{name}"', program)
        self.assertIn("shared.add(rule, saved)", program)
        self.assertIn("shared.add(rule, unexpected)", program)

    def test_scoped_clients_share_the_previous_open_reference(self):
        latest = bench.workload_catalog(7)
        previous = bench.workload_catalog(6)
        self.assertEqual({k for k in latest if latest[k] != previous[k]}, {"xhttp-client"})
        case = latest["xhttp-client"]
        self.assertEqual(case.reference, previous["xhttp-client"].reference)
        for version in range(1, 7):
            self.assertEqual(bench.workload_catalog(version)["xhttp-client"].scenarios,
                             ("open", "open-tls", "stats"))
        self.assertEqual(case.scenarios[-2:], ("scoped", "scoped-tls"))
        source = bench.BINDINGS / "xhttp-client" / "bench" / (case.source + ".xl")
        program = source.read_text(encoding="utf8")
        for name in case.scenarios[-2:]:
            self.assertIn(f'args[3] == "{name}"', program)

    def test_provider_and_slot_measurements_preserve_both_earlier_catalogs(self):
        current = bench.workload_catalog(bench.WORKLOAD_VERSION)
        self.assertEqual(current["xacme"].scenarios, ("count", "id", "index", "missing"))
        self.assertEqual(current["xhttp-server"].scenarios, ("state", "retain", "status"))
        for version in (1, 2):
            old = bench.workload_catalog(version)
            self.assertEqual(old["xacme"].scenarios, ("count", "id"))
            self.assertEqual(old["xhttp-server"].scenarios, ("state", "retain"))
        for key, condition in (("xacme", 'name == "{}"'), ("xhttp-server", 'args[3] == "{}"')):
            case = current[key]
            driver = bench.BINDINGS / key / "bench" / (case.source + ".xl")
            program = driver.read_text(encoding="utf8")
            for scenario in case.scenarios:
                self.assertIn(condition.format(scenario), program)
        self.assertEqual(bench.CASES, current)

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

    def test_delay_precedes_both_sides_of_each_pair(self):
        image = self.root / "bench"
        for delay in (0, 4500):
            raw = self.root / f"samples-{delay}.jsonl"
            events = []

            def run(command, folder, env, timeout):
                self.assertEqual((command[0], folder, timeout), (image, image.parent, 90))
                events.append(command[1:])
                return "1 0.1 0 0\n8 0.2 0 0\n"

            with patch.object(driver.time, "sleep", side_effect=events.append), patch.object(driver, "run", run):
                driver.collect_samples(raw, image, {}, 2, 8, ["dispatch"], delay)
            args = [[kind, "8", "dispatch"] for kind in ("c", "xlang", "xlang", "c")]
            self.assertEqual(events, [step for row in args for step in (4.5, row)] if delay else args)
            self.assertEqual([json.loads(line)["args"] for line in raw.read_text().splitlines()], args)
            self.assertEqual(driver.summarize(raw, 2, 8)["warm"]["c"]["samples"], 2)

    def test_invalid_delay_before_build(self):
        for value in (-1, 0.5, True, 2**31):
            with self.assertRaisesRegex(ValueError, "millisecond delay"):
                bench.measure(self.root / "sdk/xl", self.root / "out", None, "both", 1, 10, sample_delay_ms=value)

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
        args = (inputs, packages, "xacme", bench.CASES["xacme"], source, ref, "resident")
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

    def test_scenario_identity_and_process_arguments(self):
        image = self.root / "driver"
        image.write_bytes(b"image")
        inputs = self.root / "inputs.json"
        inputs.write_bytes(b"{}")
        folder = self.root / "payload_into"
        folder.mkdir()
        raw = folder / "samples.jsonl"
        report = folder / "report.json"
        args = (folder, image, "compiler", "dynamic", 1, 4)

        def record(name, suffix, wrong=None):
            rows = [dict(pair=1, kind=k, args=[k, "4", *suffix], stdout="1 0.1 1 0\n4 0.2 4 0")
                    for k in ("c", "xlang")]
            if wrong is not None:
                rows[1]["args"] = wrong
            raw.write_text("".join(json.dumps(row) + "\n" for row in rows))
            # Use matching hashes and identical measurements in all controls.
            entry = dict(linkage="dynamic", pairs=1, warm=4, compilerSha256="compiler",
                         imageSha256=bench.digest(image), inputsSha256=bench.digest(inputs),
                         samplesSha256=bench.digest(raw), measurements=bench.summarize(raw, 1, 4))
            if name:
                entry.update(scenario=name, scenarioArgs=suffix)
            report.write_text(json.dumps(entry))
            return entry

        for suffix in ([], [folder.name]):
            expected = record(folder.name, suffix)
            self.assertEqual(bench.verify_pair(*args, scenario_args=suffix), expected)
        record("payload_range", ["payload_range"])
        with self.assertRaisesRegex(ValueError, "scenario"):
            bench.verify_pair(*args)
        for wrong in ([], ["xlang", "4", "payload_range"], ["c", "4", folder.name],
                      ["xlang", "8", folder.name], ["xlang", "4"]):
            record(folder.name, [folder.name], wrong)
            with self.assertRaisesRegex(ValueError, "arguments"):
                bench.verify_pair(*args, scenario_args=[folder.name])
        for name in (None, folder.name):
            record(name, [])
            with self.assertRaisesRegex(ValueError, "scenario"):
                bench.verify_pair(*args, scenario_args=[folder.name])

    def test_single_mismatch_survives_median_and_reversed_process_order(self):
        raw = self.root / "samples.jsonl"
        rows = []
        for pair, kind in driver.order(3):
            allocation = 1 if pair == 1 and kind == "c" else 0
            reallocation = 1 if pair == 2 and kind == "xlang" else 0
            rows.append(dict(pair=pair, kind=kind, stdout=f"1 0 {allocation} 0\n4 0 8 {reallocation}"))
        raw.write_text("".join(json.dumps(row) + "\n" for row in rows), encoding="utf8")
        counts = {}
        stats = driver.summarize(raw, 3, 4, counts=counts)
        for phase in ("cold", "warm"):
            self.assertEqual(stats[phase]["c"]["medianAllocations"], stats[phase]["xlang"]["medianAllocations"])
            self.assertEqual(stats[phase]["c"]["medianReallocations"], stats[phase]["xlang"]["medianReallocations"])
        self.assertEqual(bench.paired_allocations(counts), {
            "cold": [dict(pair=1, c=(1, 0), xlang=(0, 0))],
            "warm": [dict(pair=2, c=(8, 0), xlang=(8, 1))]})

    def test_pair_comparison_keeps_exact_counts_above_double_precision(self):
        big = 2**53
        counts = {"cold": {1: dict(c=(0, 0), xlang=(0, 0))},
                  "warm": {1: dict(c=(big, 0), xlang=(big + 1, 0))}}
        self.assertEqual(bench.paired_allocations(counts), {
            "warm": [dict(pair=1, c=(big, 0), xlang=(big + 1, 0))]})

    def test_sample_shape_and_order(self):
        raw = self.root / "samples.jsonl"
        for count, order, seconds in ((4, ("xlang", "c"), "1"), (4, ("c",), "1"),
                                      (3, ("c", "xlang"), "1"), (4, ("c", "xlang"), "nan")):
            raw.write_text("".join(json.dumps(dict(pair=1, kind=kind,
                                                   stdout=f"1 0.001 2 0\n{count} {seconds} 4 0")) + "\n"
                                   for kind in order))
            with self.assertRaises(ValueError):
                bench.summarize(raw, 1, 4)

    def native_package(self, folder):
        folder.mkdir(parents=True)
        name = folder.name
        dynamic = folder / (name + (".dll" if os.name == "nt" else ".so"))
        static = folder / (name + ".a")
        dynamic.write_bytes((name + " dynamic").encode())
        static.write_bytes((name + " static").encode())
        variant = folder / "static.json"
        variant.write_text(json.dumps(dict(links=[static.name], native=dict(sha256=bench.digest(static)))))
        manifest = folder / "xlang.package.json"
        manifest.write_text(json.dumps(dict(links=[dynamic.name], native=dict(
            sha256=bench.digest(dynamic), variants=dict(static=variant.name)))))
        return manifest, dynamic, static

    def test_replay_checks_provider_and_dependency_copies(self):
        packages = self.root / "extlibs"
        work = self.root / "run"
        work.mkdir()
        source, ref = self.root / "example.xl", self.root / "reference.c"
        source.write_bytes(b"program")
        ref.write_bytes(b"reference")
        case = bench.CASES["xhttp-policy"]
        files = [source, ref]
        copies = []
        for name in (*case.dependencies, "xhttp-policy"):
            manifest, dynamic, static = self.native_package(packages / name)
            files.extend((manifest, dynamic))
            local = work / dynamic.name
            local.write_bytes(dynamic.read_bytes())
            copies.append(local)
        self.assertEqual(len(copies), 2)
        inputs = work / "inputs.json"
        args = (inputs, packages, "xhttp-policy", case, source, ref, "dynamic")
        rows = [dict(path=str(p), sha256=bench.digest(p)) for p in files]
        inputs.write_text(json.dumps(dict(complete=True, files=rows)))
        bench.verify_sources(*args)
        for local in copies:
            saved = local.read_bytes()
            local.write_bytes(b"different provider")
            with self.assertRaisesRegex(ValueError, "library copy"):
                bench.verify_sources(*args)
            local.unlink()
            with self.assertRaisesRegex(ValueError, "library copy"):
                bench.verify_sources(*args)
            local.write_bytes(saved)
        inputs.write_text(json.dumps(dict(complete=True, files=rows[:-1])))
        with self.assertRaisesRegex(ValueError, "dynamic benchmark provider"):
            bench.verify_sources(*args)

    def replay_fixture(self, *, sdk=None, extras=()):
        xl = (sdk or self.root / "sdk") / ("xl.exe" if os.name == "nt" else "xl")
        packages = xl.parent / "extlibs"
        manifest, _, static = self.native_package(packages / "xcron")
        lib = ("xl.dll", "xlc.dll") if os.name == "nt" else ("libxl.so", "libxlc.so")
        for path in (xl, xl.parent / "include/xrt.h", *(xl.parent / k for k in lib)):
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"test")

        def collect(compiler, work, name, mode, pairs, warm, *, source, reference, scenarios, **kwargs):
            work.mkdir(parents=True)
            image = work / (name + ("-bench.exe" if os.name == "nt" else "-bench"))
            image.write_bytes(b"build")
            files = [dict(path=str(p), sha256=bench.digest(p)) for p in (source, reference, manifest, static, *extras)]
            artifact = dict(path=str(image), sha256=bench.digest(image))
            inputs = work / "inputs.json"
            inputs.write_text(json.dumps(dict(complete=True, files=files, artifact=artifact)))
            for i, scenario in enumerate(scenarios):
                folder = work / scenario
                folder.mkdir()
                raw = folder / "samples.jsonl"
                samples = [dict(pair=1, kind=k, args=[k, str(warm), scenario], stdout=f"1 0.1 1 0\n4 0.2 4 {count}")
                           for k, count in (("c", 0), ("xlang", i))]
                raw.write_text("".join(json.dumps(row) + "\n" for row in samples))
                row = dict(linkage=mode, pairs=pairs, warm=warm, scenario=scenario,
                           scenarioArgs=[scenario], compilerSha256=bench.digest(compiler),
                           imageSha256=bench.digest(image), inputsSha256=bench.digest(inputs),
                           samplesSha256=bench.digest(raw), measurements=bench.summarize(raw, pairs, warm))
                if kwargs.get("sample_delay_ms"):
                    row["sampleDelayMs"] = kwargs["sample_delay_ms"]
                (folder / "report.json").write_text(json.dumps(row))

        return xl, manifest, collect

    @patch.dict(bench.CASES, xcron=bench.workload_catalog(7)["xcron"])
    def test_compact_replay_rechecks_inputs_samples_and_archive_without_builds(self):
        xl, manifest, collect = self.replay_fixture()
        out = self.root / "records"
        args = (xl, out, ["xcron"], "static", 1, 4)
        counts = {}
        with patch.object(bench, "measure_installed", side_effect=collect):
            data = bench.measure(*args, allocation_pairs=counts)
        self.assertEqual(data["schema"], 3)
        archive = out / "records.zip"
        self.assertEqual(bench.digest(archive), data["recordsSha256"])
        self.assertEqual(set(out.iterdir()), {archive, out / "report.json"})
        with bench.ZipFile(archive) as raw:
            self.assertEqual(set(raw.namelist()), {
                "xcron/static/inputs.json", "xcron/static/compile/report.json",
                "xcron/static/compile/samples.jsonl", "xcron/static/match/report.json",
                "xcron/static/match/samples.jsonl"})
            saved = {name: raw.read(name) for name in raw.namelist()}
        with patch.object(bench, "measure_installed", side_effect=AssertionError("unexpected build")):
            replay = {}
            self.assertEqual(bench.measure(*args, verify_only=True, allocation_pairs=replay), data)
            self.assertEqual(counts, replay)
            old = manifest.read_bytes()
            manifest.write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "SDK"):
                bench.measure(*args, verify_only=True)
            manifest.write_bytes(old)
            with bench.ZipFile(archive, "w") as raw:
                for name, payload in saved.items():
                    raw.writestr(name, payload + (b" " if name.endswith("samples.jsonl") else b""))
            with self.assertRaisesRegex(ValueError, "archive changed"):
                bench.measure(*args, verify_only=True)
            data["recordsSha256"] = bench.digest(archive)
            (out / "report.json").write_text(json.dumps(data))
            with self.assertRaisesRegex(ValueError, "stale benchmark"):
                bench.measure(*args, verify_only=True)
        self.assertEqual(set(out.iterdir()), {archive, out / "report.json"})

    @patch.dict(bench.CASES, xcron=bench.workload_catalog(7)["xcron"])
    def test_replay_after_cleanup_checks_relocated_sources_helpers_and_nested_sdk(self):
        original = self.root / "first"
        bindings = original / "lib/bindings"
        target = bindings / "xcron/bench"
        target.mkdir(parents=True)
        for key in ("workload.xl", "reference.c"):
            (target / key).write_text(key)
        helper = original / "test" / "paired.xl"
        helper.parent.mkdir()
        helper.write_text("helper")
        old_sdk = original / "release"
        new_sdk = self.root / "second-sdk"
        xl, _, collect = self.replay_fixture(sdk=old_sdk, extras=(helper,))
        out = self.root / "records"
        args = (out, ["xcron"], "static", 1, 4)
        roots = (original, old_sdk)
        with patch.object(bench, "ROOT", original), patch.object(bench, "BINDINGS", bindings), \
                patch.object(bench, "measure_installed", side_effect=collect):
            data = bench.measure(old_sdk / xl.name, *args)
        before = {p.name: p.read_bytes() for p in out.iterdir()}
        new_repo = self.root / "second"
        old_sdk.rename(new_sdk)
        original.rename(new_repo)
        self.assertFalse(original.exists())
        new_xl = new_sdk / xl.name
        with patch.object(bench, "ROOT", new_repo), patch.object(bench, "BINDINGS", new_repo / "lib/bindings"), \
                patch.object(bench, "measure_installed", side_effect=AssertionError("unexpected build")):
            with self.assertRaisesRegex(ValueError, "benchmark input"):
                bench.measure(new_xl, *args, verify_only=True)
            replay = dict(verify_only=True, recorded_roots=roots)
            self.assertEqual(bench.measure(new_xl, *args, **replay), data)
            for path in (new_repo / "test/paired.xl", new_repo / "lib/bindings/xcron/bench/workload.xl"):
                saved = path.read_bytes()
                path.write_bytes(b"changed")
                with self.assertRaisesRegex(ValueError, "benchmark input"):
                    bench.measure(new_xl, *args, **replay)
                path.write_bytes(saved)
            with self.assertRaisesRegex(ValueError, "benchmark input"):
                bench.measure(new_xl, *args, verify_only=True, recorded_roots=(original, original / "other"))
        self.assertEqual({p.name: p.read_bytes() for p in out.iterdir()}, before)
        self.assertFalse(original.exists())

    def test_foreign_compact_inputs_use_recorded_paths_and_library_names(self):
        for roots, compiler, libraries, external in [
            (("/model", "/model/temp/sdk"), "xl", ("libxlc.so", "libxl.so"), "/usr/include/header.h"),
            ((r"E:\code", r"E:\code\temp\sdk"), "xl.exe", ("xlc.dll", "xl.dll"), r"C:\sdk\header.h"),
        ]:
            with self.subTest(compiler=compiler):
                here = self.root / compiler
                xl = here / compiler
                for key in (compiler, *libraries, "include/xrt.h"):
                    path = here / key
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_bytes(key.encode())
                with patch.object(bench, "ROOT", self.root):
                    locations = bench.replay_locations(roots, here)
                self.assertEqual(set(bench.toolchain(xl, locations)), {compiler, *libraries, "include/xrt.h"})
                self.assertEqual(bench.input_path(roots[0] + "/test/ref.c", locations), self.root / "test/ref.c")
                self.assertEqual(bench.input_path(roots[1] + "/include/xrt.h", locations), here / "include/xrt.h")
                self.assertNotIsInstance(bench.input_path(external, locations), Path)
                with self.assertRaisesRegex(ValueError, "escapes"):
                    bench.input_path(roots[1] + "/../stale.h", locations)
                with self.assertRaisesRegex(ValueError, "absolute"):
                    bench.input_path("stale.h", locations)

    @patch.dict(bench.CASES, xcron=bench.workload_catalog(7)["xcron"])
    def test_cross_platform_replay_uses_the_original_compiler_receipts(self):
        # Generate two small local scenarios, then encode the paths as the other OS would.
        windows = os.name != "nt"
        remote = bench.PureWindowsPath("D:/sources") if windows else bench.PurePosixPath("/model")
        cli = "xl.exe" if windows else "xl"
        libs = ("xlc.dll", "xl.dll") if windows else ("libxlc.so", "libxl.so")
        repo = self.root / "checkout"
        bindings = repo / "lib/bindings"
        driver_dir = bindings / "xcron/bench"
        driver_dir.mkdir(parents=True)
        for filename in ("workload.xl", "reference.c"):
            (driver_dir / filename).write_text(filename)
        helper = repo / "shared.xl"
        helper.write_text("helper")
        sdk = repo / "sdk"
        xl, _, collect = self.replay_fixture(sdk=sdk, extras=(helper,))
        dest = self.root / "records"
        args = (dest, ["xcron"], "static", 1, 4)
        with patch.object(bench, "ROOT", repo), patch.object(bench, "BINDINGS", bindings), \
                patch.object(bench, "measure_installed", side_effect=collect):
            data = bench.measure(xl, *args)
        for key in (cli, *libs):
            (sdk / key).write_bytes(b"test")
        data["toolchain"] = {k: bench.digest(sdk / k) for k in (cli, *libs, "include/xrt.h")}
        archive = dest / "records.zip"
        with bench.ZipFile(archive) as z:
            entries = {key: z.read(key) for key in z.namelist()}
        inputs = "xcron/static/inputs.json"
        info = json.loads(entries[inputs])
        for row in info["files"]:
            row["path"] = str(remote.joinpath(*Path(row["path"]).relative_to(repo).parts))
        info["artifact"]["path"] = str(remote / ("xcron-bench.exe" if windows else "xcron-bench"))
        entries[inputs] = json.dumps(info).encode()
        group = data["packages"]["xcron"]["static"]
        group["inputsSha256"] = hashlib.sha256(entries[inputs]).hexdigest()
        for scenario, case in group["scenarios"].items():
            key = f"xcron/static/{scenario}/report.json"
            raw = json.loads(entries[key])
            raw["inputsSha256"] = group["inputsSha256"]
            entries[key] = json.dumps(raw).encode()
            case["reportSha256"] = hashlib.sha256(entries[key]).hexdigest()
        with bench.ZipFile(archive, "w") as z:
            for key, entry in entries.items():
                z.writestr(key, entry)
        data["recordsSha256"] = bench.digest(archive)
        (dest / "report.json").write_text(json.dumps(data))
        replay = dict(verify_only=True, recorded_roots=(str(remote), str(remote / "sdk")))
        with patch.object(bench, "ROOT", repo), patch.object(bench, "BINDINGS", bindings), \
                patch.object(bench, "measure_installed", side_effect=AssertionError("unexpected build")):
            self.assertEqual(bench.measure(sdk / cli, *args, **replay), data)
            helper.write_text("different")
            with self.assertRaisesRegex(ValueError, "benchmark input"):
                bench.measure(sdk / cli, *args, **replay)

    def test_mixed_platform_recorded_roots_are_invalid(self):
        for roots in (("/repo", "C:/sdk"), ("D:/repo", "/sdk")):
            with self.assertRaisesRegex(ValueError, "distinct absolute"):
                bench.replay_locations(roots, self.root)

    def test_relocation_rejects_invalid_roots_and_non_archived_runs(self):
        xl, _, collect = self.replay_fixture()
        out = self.root / "legacy"
        args = (xl, out, ["xcron"], "static", 1, 4)
        roots = (self.root, xl.parent)
        with self.assertRaisesRegex(ValueError, "verify-only"):
            bench.measure(*args, recorded_roots=roots)
        self.assertFalse(out.exists())
        for wrong in ((Path("relative"), xl.parent), (self.root, self.root), (self.root / "../x", xl.parent)):
            with self.assertRaisesRegex(ValueError, "distinct absolute"):
                bench.replay_locations(wrong, xl.parent)
        with self.assertRaisesRegex(ValueError, "escapes"):
            bench.input_path(xl.parent / ".." / "other", bench.replay_locations(roots, xl.parent))
        with patch.dict(bench.CASES, xcron=bench.workload_catalog(7)["xcron"]), \
                patch.object(bench, "measure_installed", side_effect=collect):
            bench.measure(*args, compact=False)
            with self.assertRaisesRegex(ValueError, "compact"):
                bench.measure(*args, verify_only=True, recorded_roots=roots)

    def test_compact_build_cleans_each_driver_on_success_and_failure(self):
        xl, _, collect = self.replay_fixture()
        out = self.root / "records"
        args = (xl, out, ["xcron"], "static", 1, 4)
        root = self.root / "bindings"
        folder = root / "xcron" / "bench"
        folder.mkdir(parents=True)
        for filename in ("first.xl", "second.xl", "reference.c"):
            (folder / filename).write_text(filename)
        other = bench.Case("second", ("foo", "bar"))
        case = bench.Case("first", ("compile", "match"), additional=(other,))
        builds = []

        def build(compiler, work, *args, **kwargs):
            self.assertFalse(any(p.exists() for p in builds))
            builds.append(work)
            collect(compiler, work, *args, **kwargs)
            (work / "copy.dll").write_bytes(b"copied")
            if fail and len(builds) == 2:
                raise RuntimeError("interrupted")

        with patch.object(bench, "BINDINGS", root), patch.dict(bench.CASES, xcron=case), \
                patch.object(bench, "measure_installed", side_effect=build):
            fail = True
            with self.assertRaisesRegex(RuntimeError, "interrupted"):
                bench.measure(*args)
            self.assertFalse(any(p.exists() for p in builds))
            self.assertFalse(out.exists())
            self.assertFalse(list(out.parent.glob("records-*")))
            fail = False
            args = (xl, self.root / "successful", *args[2:])
            data = bench.measure(*args)
            self.assertEqual(len(builds), 4)
            self.assertFalse(any(p.exists() for p in builds))
            self.assertEqual(data, bench.measure(*args, verify_only=True))
            self.assertEqual({p.name for p in args[1].iterdir()}, {"records.zip", "report.json"})

    def test_replay_verifies_each_image_and_rejects_colliding_names(self):
        xl, _, collect = self.replay_fixture()
        root = self.root / "bindings"
        bench_dir = root / "xcron" / "bench"
        bench_dir.mkdir(parents=True)
        for file in ("first.xl", "second.xl", "reference.c"):
            (bench_dir / file).write_text(file)
        args = (xl, self.root / "multi", ["xcron"], "static", 1, 4)
        second = bench.Case("second", ("foo", "bar"))
        first = bench.Case("first", ("compile", "match"), additional=(second,))
        with patch.object(bench, "BINDINGS", root), patch.dict(bench.CASES, xcron=first):
            with patch.object(bench, "measure_installed", side_effect=collect) as build:
                counts = {}
                data = bench.measure(*args, allocation_pairs=counts, compact=False)
                self.assertEqual(build.call_count, 2)
            row = data["packages"]["xcron"]["static"]
            self.assertEqual(row["additionalPrograms"]["second"]["scenarios"], ["foo", "bar"])
            self.assertEqual(set(row["scenarios"]), {"compile", "match", "foo", "bar"})
            self.assertEqual(bench.allocation_report(data, counts)["scenarios"], 4)
            self.assertEqual(bench.measure(*args, verify_only=True), data)
            directory = args[1] / "xcron/static/programs/second"
            (directory / ("xcron-bench.exe" if os.name == "nt" else "xcron-bench")).write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "image does not match"):
                bench.measure(*args, verify_only=True)

        for case in (bench.Case("first", ("other",)), bench.Case("duplicate", ("match",))):
            invalid = bench.Case("first", ("compile", "match"), additional=(case,))
            with patch.dict(bench.CASES, xcron=invalid), self.assertRaisesRegex(ValueError, "duplicate benchmark"):
                bench.measure(*args, verify_only=True)

    @patch.dict(bench.CASES, xcron=bench.workload_catalog(7)["xcron"])
    def test_replay_verifies_the_whole_run_without_building_or_rewriting(self):
        xl, manifest, collect = self.replay_fixture()
        out = self.root / "results"
        args = (xl, out, ["xcron"], "static", 1, 4)
        with patch.object(bench, "measure_installed", side_effect=collect):
            result = bench.measure(*args, compact=False)
            paced = (xl, self.root / "paced", *args[2:])
            delayed = bench.measure(*paced, sample_delay_ms=900, compact=False)
        self.assertEqual(result["workloadVersion"], bench.WORKLOAD_VERSION)
        self.assertEqual(delayed["sampleDelayMs"], 900)
        self.assertNotIn("sampleDelayMs", result)
        self.assertEqual(bench.measure(*paced, sample_delay_ms=900, verify_only=True), delayed)
        with self.assertRaisesRegex(ValueError, "parameters changed"):
            bench.measure(*paced, verify_only=True)
        case = paced[1] / "xcron/static/compile/report.json"
        altered = bench.read(case)
        del altered["sampleDelayMs"]
        case.write_text(json.dumps(altered))
        with self.assertRaisesRegex(ValueError, "stale benchmark"):
            bench.measure(*paced, sample_delay_ms=900, verify_only=True)
        self.assertEqual(result["schema"], 2)
        report = out / "report.json"
        before = {f: (f.stat().st_mtime_ns, f.read_bytes()) for f in out.rglob("*") if f.is_file()}
        with patch.object(bench, "measure_installed", side_effect=AssertionError("unexpected build")):
            pairs = {}
            verified = bench.measure(*args, verify_only=True, allocation_pairs=pairs)
            proof = bench.allocation_report(verified, pairs)
            self.assertEqual(proof["scenarios"], 2)
            self.assertEqual(proof["allWarmMatch"], 1)
            self.assertEqual(len(proof["differences"]), 2 - proof["allMatch"])
            with self.assertRaisesRegex(ValueError, "cover"):
                bench.allocation_report(verified, {})
            self.assertEqual(result, verified)
            self.assertTrue(bench.allocation_summary(verified).startswith("1/2 "))
            self.assertEqual(before, {f: (f.stat().st_mtime_ns, f.read_bytes()) for f in out.rglob("*") if f.is_file()})
            legacy = dict(result)
            legacy.pop("workloadVersion")
            report.write_text(json.dumps(legacy))
            self.assertEqual(bench.measure(*args, verify_only=True), legacy)
            report.write_text(json.dumps(dict(legacy, workloadVersion=0)))
            with self.assertRaisesRegex(ValueError, "unknown XRT workload"):
                bench.measure(*args, verify_only=True)
            report.write_bytes(before[report][1])
            for options in ((["xcron"], "both", 1, 4), (None, "static", 1, 4), (["xcron"], "static", 1, 8)):
                with self.assertRaises(ValueError):
                    bench.measure(xl, out, *options, verify_only=True)
            with self.assertRaisesRegex(ValueError, "xhttp-build"):
                bench.measure(*args, xhttp_build=out, verify_only=True)
            for path in (xl, manifest, out / "xcron/static/compile/samples.jsonl"):
                original = path.read_bytes()
                path.write_bytes(b"changed")
                with self.assertRaises(ValueError):
                    bench.measure(*args, verify_only=True)
                path.write_bytes(original)
            result["packages"]["xcron"]["static"]["scenarios"].pop("compile")
            report.write_text(json.dumps(result))
            with self.assertRaisesRegex(ValueError, "summary differs"):
                bench.measure(*args, verify_only=True)
            report.write_bytes(before[report][1])
            path = out / "xcron/static/inputs.json"
            changed = bench.read(path)
            changed["artifact"]["sha256"] = "0" * 64
            path.write_text(json.dumps(changed))
            with self.assertRaisesRegex(ValueError, "image does not match"):
                bench.measure(*args, verify_only=True)


if __name__ == "__main__":
    unittest.main()
