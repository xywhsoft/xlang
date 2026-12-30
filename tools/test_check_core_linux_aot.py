"""Check the offline Linux guest's statistics result transfer and numerical oracle."""
import json
import subprocess
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch
import tempfile
import unittest

from check_core_linux_aot import cases, math_reference, run, verify_in_temp
from core_nsq_linux import SCENARIOS, read_stats
from check_pkg_math_extlib import expected, prepare_inputs, samples


class SocketCANTests(unittest.TestCase):
    def test_direct_examples_run_before_the_guest_gateway(self):
        from check_ml_extlibs import ROOT
        with tempfile.TemporaryDirectory() as folder:
            items = list(cases(ROOT / "lib/bindings/canbus", Path(folder)))
        names = [p.name for p, _, _ in items]
        self.assertEqual(names[:2], ["loopback.xl", "socketcan.xl"])
        self.assertNotIn("stream.xl", names)
        self.assertEqual([(p.name, args) for p, _, args in items if args],
                         [("demo.xl", " 29536"), ("virtual.xl", " 29536")])
        self.assertEqual(items[0][1], "000102ff\n")

    def test_exact_independent_bus_traffic_and_phase_order(self):
        from core_canbus_linux import traffic
        payload = "00FF102030405060" * 8
        common = ["123#00AB7FFF", "456#FE00CAFE", "00000123#", "00000456#", "7FF#FF00010203040506",
                  "1FFFFFFF#0102030405060708", "00000012##5" + payload, "012##5" + payload]
        direct = ["321#000102FF", *common, "0000012A#41", "130#42", "125#43", "125#44",
                  "00000125#45", "000##4", "000#46", "701#47"]
        report = ["OBSERVED " + x for x in direct] + ["SOCKETCAND-START"]
        report += ["OBSERVED " + x for x in common] + ["VCAN-END"]
        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder) / "serial.log"
            log.write_text("\n".join(report), encoding="ascii")
            self.assertEqual(traffic(log), {"socketCAN": direct, "socketcand": common})
            for bad in (report[1:], report[:-1], report + report, report + ["OBSERVED 000#"],
                        report[:4] + ["OBSERVED 123#"] + report[5:],
                        report[:1] + ["OBSERVED bad"] + report[1:],
                        [report[1], report[0], *report[2:]]):
                log.write_text("\n".join(bad), encoding="ascii")
                with self.assertRaises(ValueError):
                    traffic(log)


class PrometheusReferenceTests(unittest.TestCase):
    def test_http_comparisons_and_window_oracle(self):
        from core_prometheus_linux import command, inputs
        from check_prometheus_extlib import check_scale, check_windows

        files = {}
        ref = inputs(files)
        self.assertEqual(len(ref["expectedSha256"]), 7)
        self.assertEqual(len(set(ref["expectedSha256"].values())), 7)
        for phase in ("before", "after"):
            classic = files["classic-" + phase]
            modern = files["openmetrics-" + phase]
            for payload in (classic, modern):
                self.assertEqual(sum(not line.startswith(b"#") for line in payload.splitlines()), 17)
            self.assertFalse(classic.endswith(b"# EOF\n"))
            self.assertTrue(modern.endswith(b"# EOF\n"))
            self.assertIn(b"# TYPE xl_jobs counter\n", modern)
            self.assertIn(b"# TYPE xl_jobs_total counter\n", classic)
        self.assertIn(b'quantile="0.5"} 3\n', files["openmetrics-before"])
        self.assertIn(b'quantile="0.5"} 5.5\n', files["openmetrics-after"])
        self.assertIn("/test-5 scrape >current", command("test-5", Path("scrape.xl")))
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "sample.prom"
            path.write_bytes(files["expected-scale"])
            self.assertEqual(check_scale(path)["series"], ref["series"])
            path.write_bytes(files["expected-recent"])
            self.assertEqual(check_windows(path)["quantilesChecked"], ref["quantilesCompared"])


class NtpReferenceTests(unittest.TestCase):
    def test_guest_arguments_cover_all_file_and_udp_inputs(self):
        from check_ml_extlibs import ROOT
        from core_ntp_linux import ARGUMENTS

        with tempfile.TemporaryDirectory() as folder:
            items = list(cases(ROOT / "lib/bindings/ntp", Path(folder)))
        self.assertEqual(len(items), 11)
        commands = {src.name: args for src, _, args in items if args}
        self.assertEqual(commands, ARGUMENTS)
        self.assertEqual(commands["loopback.xl"].split(), ["18123", "18124", "18125"])
        self.assertEqual(commands["vectors.xl"].strip(), "/vectors.txt")
        self.assertEqual(commands["agreement.xl"].strip(), "/consensus.txt")

    def test_consensus_oracle_checks_all_outcomes_and_source_counts(self):
        from check_ntp_extlib import consensus_file

        with tempfile.TemporaryDirectory() as folder:
            path, counts = consensus_file(Path(folder))
            rows = iter(path.read_text(encoding="ascii").splitlines())
            self.assertEqual(counts, {"accepted": 161, "ambiguous": 15, "insufficient": 80})
            accepted = 0
            sizes = set()
            for _ in range(256):
                header = next(rows).split()
                size, _, minimum = map(int, header[:3])
                sizes.add(size)
                if header[3] != "reject":
                    accepted += 1
                    self.assertLessEqual(int(header[3]), int(header[4]))
                    votes = set(map(int, header[6].split(",")))
                    self.assertTrue(votes.issubset(range(size)))
                    self.assertGreaterEqual(len(votes), max(minimum, size // 2 + 1))
                for _ in range(size):
                    self.assertEqual(len(bytes.fromhex(next(rows).split()[1])), 48)
            self.assertEqual(sizes, set(range(3, 9)))
            self.assertEqual(accepted, counts["accepted"])
            self.assertEqual(list(rows), [])


class VectorReferenceTests(unittest.TestCase):
    def test_include_the_same_precision_checks_as_the_host(self):
        from check_embeddings_extlib import precision_reference as word_reference
        from check_vectordb_extlib import precision_reference as index_reference

        with tempfile.TemporaryDirectory() as folder, patch("check_core_linux_aot.fixtures", return_value=()):
            root = Path(folder)
            host = root / "host"
            host.mkdir()
            for name, sample in (("embeddings", word_reference(host)), ("vectordb", index_reference(host)[0])):
                with self.subTest(package=name):
                    actual = [(source, expected, args) for source, expected, args in cases(root / name, root)
                              if source.name == sample.name]
                    self.assertEqual(actual, [(root / sample.name, "", "")])
                    self.assertEqual(sample.read_bytes(), actual[0][0].read_bytes())


class PresentationTests(unittest.TestCase):
    def test_guest_file_names_and_operands(self):
        from core_pptx_linux import arguments, dump, outputs

        self.assertEqual(arguments(Path("notes.xl")), " notes.pptx /sample.png")
        self.assertEqual(arguments(Path("roundtrip.xl")), " roundtrip.pptx /sample.png")
        self.assertEqual(arguments(Path("briefing.xl")), " briefing.pptx")
        self.assertEqual(arguments(Path("errors.xl")), "")
        self.assertEqual(outputs("errors"), ())
        script = []
        dump(script, "notes")
        self.assertIn("echo BEGIN-notes.pptx", script)
        self.assertIn("echo END-notes.pptx.cleared.pptx", script)

    def test_reassemble_guest_zip_without_losing_line_endings_or_zeroes(self):
        from core_pptx_linux import recover

        start, end = b"BEGIN-table.pptx", b"END-table.pptx"
        data = [b" 50 4b 03 04 00 0a 0d", b" ff 00 00"]
        self.assertEqual(recover([b"boot", start, *data, end, b"PASSED-3"], "table.pptx"),
                         b"PK\x03\x04\0\n\r\xff\0\0")
        for invalid in ([start, *data], [end, *data, start], [start, start, *data, end]):
            with self.assertRaises(RuntimeError):
                recover(invalid, "table.pptx")
        for chunks in ([], [b"00"], [b"bad header"], [*data, b""], [*data, b" 0"]):
            with self.assertRaises(ValueError):
                recover([start, *chunks, end], "table.pptx")


class DataframeReferenceTests(unittest.TestCase):
    def test_guest_includes_the_same_window_checks_as_windows(self):
        from check_dataframe_extlib import window_reference

        with tempfile.TemporaryDirectory() as folder, patch("check_core_linux_aot.fixtures", return_value=()):
            root = Path(folder)
            host = root / "host"
            host.mkdir()
            expected, stats = window_reference(host)
            actual = [(p, stdout, args) for p, stdout, args in cases(root / "dataframe", root)
                      if p.name == expected.name]
            self.assertEqual(actual, [(root / expected.name, "", "")])
            self.assertEqual(actual[0][0].read_bytes(), expected.read_bytes())
            self.assertEqual(stats["cellsPerMode"], 5652)
            self.assertEqual(stats["timeWindows"]["cellsPerMode"], 7336)


class CleanupTests(unittest.TestCase):
    def test_guest_timeout_reports_progress_and_releases_the_image(self):
        with tempfile.TemporaryDirectory() as folder, patch("check_core_linux_aot.initrd"), \
                patch("check_core_linux_aot.start") as start:
            work = Path(folder)
            image = work / "guest.img"
            image.write_bytes(b"image")
            (work / "serial.log").write_bytes(b"startup" + b"." * 1200 + b"PASSED-24\r\n")
            proc = unittest.mock.Mock()
            start.return_value.__enter__.return_value = (proc, None)
            proc.wait.side_effect = subprocess.TimeoutExpired("qemu", 1560)
            with self.assertRaisesRegex(RuntimeError, "PASSED-24") as error:
                run(work, "qemu", [None] * 26, {})
            proc.wait.assert_called_once_with(timeout=1560)
            self.assertNotIn("startup", str(error.exception))
            self.assertFalse(image.exists())

    def test_release_delayed_compiler_handle_on_interruption(self):
        cleanup = tempfile.TemporaryDirectory.cleanup
        attempts = []

        def locked_once(temporary):
            attempts.append(temporary.name)
            if len(attempts) == 1:
                error = PermissionError("guest working directory still in use")
                error.winerror = 32
                raise error
            cleanup(temporary)

        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder).resolve()
            with patch("check_core_linux_aot.verify_linux", side_effect=KeyboardInterrupt), \
                    patch.object(tempfile.TemporaryDirectory, "cleanup", locked_once), \
                    patch("check_core_linux_aot.time.sleep") as delay:
                with self.assertRaises(KeyboardInterrupt):
                    verify_in_temp(SimpleNamespace(name="embeddings"), root)
            self.assertEqual(len(attempts), 2)
            self.assertEqual(attempts[0], attempts[1])
            delay.assert_called_once_with(0.25)
            self.assertEqual(list(root.iterdir()), [])

    def test_preserve_receipt_only_after_success(self):
        def run(args, work):
            (work / "cache").mkdir()
            (work / "serial.log").write_bytes(b"results")
            return {"tests": [{"case": "example"}]}

        with tempfile.TemporaryDirectory() as folder, patch("check_core_linux_aot.verify_linux", side_effect=run):
            root = Path(folder).resolve()
            receipt = verify_in_temp(SimpleNamespace(name="vectordb"), root)
            self.assertEqual([receipt], list(root.iterdir()))
            self.assertTrue(json.loads(receipt.read_text(encoding="utf-8"))["scratchRemoved"])

    def test_failed_or_interrupted_run_preserves_existing_directories(self):
        def fail(args, work):
            (work / "guest.img").write_bytes(b"partial")
            raise error

        with tempfile.TemporaryDirectory() as folder, patch("check_core_linux_aot.verify_linux", side_effect=fail):
            root = Path(folder).resolve()
            sibling = root / "downloads"
            sibling.mkdir()
            for error in (RuntimeError, KeyboardInterrupt):
                with self.assertRaises(error):
                    verify_in_temp(SimpleNamespace(name="pcap"), root)
                self.assertEqual([sibling], list(root.iterdir()))


class BrokerTests(unittest.TestCase):
    def test_reject_missing_topics_unfinished_messages_and_changed_counts(self):
        topics = []
        for name, (count, retries, expired) in SCENARIOS.items():
            channel = {"message_count": count, "requeue_count": retries, "timeout_count": expired,
                       "depth": 0, "in_flight_count": 0, "deferred_count": 0}
            topics.append({"topic_name": name, "message_count": count, "depth": 0, "channels": [channel]})

        def read(items):
            body = json.dumps({"topics": items})
            log.write_text(f"BEGIN-NSQ-STATS\n{body}\nEND-NSQ-STATS\n", encoding="utf-8")
            return read_stats(log)

        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder) / "serial.log"
            self.assertEqual(read(topics)["window"]["timeout_count"], 2)
            for invalid in (topics[1:], topics + [topics[0]]):
                with self.assertRaises(ValueError):
                    read(invalid)
            live = topics[-1]["channels"][0]
            for key in live:
                live[key] += 1
                with self.assertRaises(ValueError):
                    read(topics)
                live[key] -= 1


class MathReferenceTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.work = Path(tmp.name)
        self.log = self.work / "serial.log"
        inputs = samples()
        prepare_inputs(self.work, inputs)
        self.rows = [",".join(map(str, expected(x, y))).encode() for x, y in inputs]
        self.start = b"BEGIN-MATH-CSV"
        self.end = b"END-MATH-CSV"

    def test_line_endings(self):
        for newline in (b"\n", b"\r\n"):
            self.log.write_bytes(newline.join([b"boot", self.start, *self.rows, self.end, b"PASSED-2"]))
            result = math_reference(self.work)
            # Include the two covariances on every row and fits/correlation where defined.
            self.assertEqual(result["results"]["comparisons"], 1_252)
            self.assertEqual((self.work / "linux.csv").read_bytes(), b"\n".join(self.rows))

    def test_missing_duplicate_and_reversed_markers(self):
        for lines in ([self.start, *self.rows], [self.start, self.start, *self.rows, self.end],
                      [self.end, *self.rows, self.start]):
            self.log.write_bytes(b"\n".join(lines))
            with self.assertRaises(RuntimeError):
                math_reference(self.work)

    def test_paired_statistics_are_required_even_when_a_fit_is_undefined(self):
        for index in (0, 2):
            # Row 0 varies, row 2 has a constant x. Neither can use the old 12-column output.
            rows = self.rows.copy()
            rows[index] = b",".join(rows[index].split(b",")[:12])
            self.log.write_bytes(b"\n".join([self.start, *rows, self.end]))
            with self.assertRaises(ValueError):
                math_reference(self.work)

    def test_wrong_row_count_missing_column_or_nonfinite_result(self):
        for rows in (self.rows[1:], self.rows + [b""], [b"1"] + self.rows[1:],
                     [b"nan," + self.rows[0].split(b",", 1)[1]] + self.rows[1:]):
            self.log.write_bytes(b"\n".join([self.start, *rows, self.end]))
            with self.assertRaises(ValueError):
                math_reference(self.work)


if __name__ == "__main__":
    unittest.main()
