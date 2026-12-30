"""Replay connection handoff reports without a compiler or a live server."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xhttp_server_relay as relay


def write(path, data):
    path.write_text(json.dumps(data), encoding="utf-8")


class RelayAllocationTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory(prefix="test-relay-")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        for mode in relay.MODES:
            self.make_records(mode)

    def make_records(self, mode, change=None):
        folder = self.root / mode
        folder.mkdir(exist_ok=True)
        image = ("a" if mode == "static" else "b") * 64
        files = [{"path": "D:\\sdk\\xhttp-server\\" + key.replace("/", "\\"),
                  "sha256": relay.digest(relay.driver.BENCH.parent / key)} for key in relay.SOURCES]
        inputs = folder / "inputs.json"
        write(inputs, dict(complete=True, artifact=dict(sha256=image), files=files))
        for case in relay.CASES:
            target = folder / case
            target.mkdir(exist_ok=True)
            raw = target / "samples.jsonl"
            with raw.open("w", encoding="utf-8") as stream:
                for pair, kind in relay.driver.order(relay.PAIRS):
                    stdout = f"1 0.000010 0 0\n{relay.WARM} 0.000111 0 0\n"
                    if change:
                        stdout = change(case, pair, kind, stdout)
                    args = [kind, str(relay.WARM), case]
                    print(json.dumps(dict(pair=pair, kind=kind, args=args, stdout=stdout)), file=stream)
            data = relay.driver.summarize(raw, relay.PAIRS, relay.WARM, scenario_args=[case])
            write(target / "report.json", dict(scenario=case, scenarioArgs=[case], linkage=mode, compilerSha256="c" * 64,
                  pairs=relay.PAIRS, warm=relay.WARM, inputsSha256=relay.digest(inputs), imageSha256=image,
                  samplesSha256=relay.digest(raw), measurements=data))

    def test_replays_after_removing_binaries(self):
        relay.verify(self.root)
        with self.assertRaisesRegex(ValueError, "stale benchmark"):
            relay.verify(self.root, "d" * 64)

    def test_single_warm_reallocation_below_median(self):
        def change(case, pair, kind, text):
            if (case, pair, kind) == ("occupied", 6, "xlang"):
                return text.replace("111 0 0", "111 0 1")
            return text

        self.make_records("dynamic", change)
        with self.assertRaisesRegex(ValueError, "dynamic/occupied warm pair 6 xlang"):
            relay.verify(self.root)

    def test_nonzero_c_and_xlang_controls_are_not_accepted(self):
        self.make_records("static", lambda *row: row[-1].replace("010 0 0", "010 1 0"))
        with self.assertRaisesRegex(ValueError, "static/publish cold pair 1 c"):
            relay.verify(self.root)

    def test_stale_reference(self):
        path = self.root / "static/inputs.json"
        proof = relay.read(path)
        proof["files"][1]["sha256"] = "0" * 64
        write(path, proof)
        with self.assertRaisesRegex(ValueError, "relay_reference.c"):
            relay.verify(self.root)

    def test_wrong_scenario_arguments(self):
        raw = self.root / "dynamic/local-occupied/samples.jsonl"
        raw.write_text(raw.read_text(encoding="utf-8").replace("local-occupied", "occupied"), encoding="utf-8")
        report = raw.with_name("report.json")
        write(report, dict(relay.read(report), samplesSha256=relay.digest(raw)))
        with self.assertRaisesRegex(ValueError, "unexpected benchmark arguments"):
            relay.verify(self.root)

    def test_does_not_touch_existing_records(self):
        with patch.object(relay.driver, "measure_records") as run:
            with self.assertRaises(FileExistsError):
                relay.measure(Path(__file__), self.root)
            run.assert_not_called()


if __name__ == "__main__":
    unittest.main()
