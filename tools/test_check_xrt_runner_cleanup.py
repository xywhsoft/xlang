"""Verify cleanup boundaries for short-lived MQTT and shared module checks."""

import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xrt_mqtt_kit as mqtt
import check_xrt_shared_consumer as shared


class RunnerScratchTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.xl = self.root / "xl"
        self.xl.touch()
        self.out = self.root / "report"
        self.previous = None

    def record_run(self, command, folder, env, *args, **kwargs):
        if self.previous is not None:
            self.assertFalse(self.previous.exists())
        self.previous = folder
        self.assertTrue(folder.is_relative_to(self.out))
        for name in ("TEMP", "TMPDIR", "TMP"):
            self.assertEqual(Path(env[name]), folder)
        (folder / "scratch").touch()
        if command[1] == "build":
            (folder / "partial-image").touch()
            raise KeyboardInterrupt
        return "ok"

    def test_mqtt_interrupted_build_cleans_previous_checks_and_jit(self):
        examples = self.root / "extlibs/xmqtt/examples"
        examples.mkdir(parents=True)
        for name in mqtt.CASES:
            (examples / (name + ".xl")).touch()
        with patch.object(mqtt, "providers", return_value=(None, None)), \
                patch.object(mqtt, "run", side_effect=self.record_run):
            with self.assertRaises(KeyboardInterrupt):
                mqtt.check(self.xl, self.out, 30)
        self.assertEqual(list(self.out.iterdir()), [])
        self.assertEqual(len(list(examples.iterdir())), len(mqtt.CASES))

    def test_shared_interrupted_build_removes_generated_sources_and_partial_modules(self):
        package = self.root / "lib/bindings/testkit"
        (package / "test").mkdir(parents=True)
        test = package / "test/case.xl"
        test.write_text("func main(...) as int\n    return 0\nend\n", encoding="utf8")
        (package / "xlang.package.json").write_text('{"artifact":{"xlSources":[]}}', encoding="utf8")
        with patch.object(shared, "ROOT", self.root), patch.object(shared, "artifacts", return_value={}), \
                patch.object(shared, "dependency_names", return_value=[]), \
                patch.object(shared, "run", side_effect=self.record_run):
            with self.assertRaises(KeyboardInterrupt):
                shared.verify(self.xl, self.out, "testkit", "case", "ok")
        self.assertEqual(list(self.out.iterdir()), [])
        self.assertTrue(test.exists())

    def test_shared_failure_record_survives_module_cleanup(self):
        failure = self.out / "dynamic/loader-failure.json"
        with TemporaryDirectory(dir=self.root) as folder:
            image = Path(folder) / "consumer"
            image.write_bytes(b"image")
            result = subprocess.CompletedProcess([], 7, b"partial", b"failed")
            with patch.object(shared.subprocess, "run", return_value=result):
                with self.assertRaisesRegex(RuntimeError, "loader-failure.json"):
                    shared.exercise_module(image, [], {}, "ok", failure_path=failure)
        self.assertFalse(image.exists())
        data = json.loads(failure.read_bytes())
        self.assertEqual((data["exitCode"], data["stdout"], data["stderr"]), (7, "partial", "failed"))
        self.assertIn("consumer", data["files"])


if __name__ == "__main__":
    unittest.main()
