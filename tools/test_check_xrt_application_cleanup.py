"""Independent application checks own a fresh work directory per executable."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_extlib_protocols as protocols
import check_xrt_companions as companions
import check_xrt_http_apps as apps
import check_xrt_http_c as http_c


class ApplicationCleanupTests(unittest.TestCase):
    def setUp(self):
        home = TemporaryDirectory()
        self.addCleanup(home.cleanup)
        self.root = Path(home.name).resolve()
        self.xl = self.root / "sdk/xl"
        self.saved = self.root / "unrelated.exe"
        self.saved.write_bytes(b"keep")
        self.work = []

    def interrupt(self, command, folder, *args, **kwargs):
        self.assertTrue(folder.is_relative_to(self.root))
        if args and isinstance(args[0], dict):
            for key in ("TMP", "TEMP", "TMPDIR"):
                self.assertEqual(args[0][key], str(folder))
        self.work.append(folder)
        (folder / "unfinished.exe").touch()
        raise KeyboardInterrupt()

    def test_interruption_cleans_each_runner_without_removing_user_files(self):
        for module, run, args in ((companions, companions.check, (self.xl,)),
                                  (http_c, http_c.check, (self.xl,)),
                                  (apps, apps.verify, (self.xl, self.root / "examples"))):
            out = self.root / module.__name__
            with self.subTest(module=module.__name__), \
                    patch.object(module, "run" if module is apps else "execute", self.interrupt):
                with self.assertRaises(KeyboardInterrupt):
                    run(*args, out, 60)
                self.assertEqual(list(out.iterdir()), [])
        with patch.object(protocols, "verify_packages"), patch.object(protocols, "check"), \
                patch.object(protocols, "execute", self.interrupt):
            with self.assertRaises(KeyboardInterrupt):
                protocols.verify(self.root, self.root, 60)
        self.assertEqual(len(set(self.work)), 4)
        self.assertFalse(any(p.exists() for p in self.work))
        self.assertEqual(self.saved.read_bytes(), b"keep")

    def test_companions_drop_each_binary_before_building_the_next(self):
        examples = self.xl.parent / "examples/extlibs"
        examples.mkdir(parents=True)
        for name in ("sample.xl", "sample_c.c"):
            (examples / name).write_bytes(b"source")

        def execute(command, work, name, *args):
            if name.endswith("-jit"):
                self.assertFalse(any(p.exists() for p in self.work))
                self.work.append(work)
            self.assertEqual(work, self.work[-1])
            if name.endswith("-build"):
                command[-1].write_bytes(b"image")
                command[-3].write_bytes(b"inputs")
            return b"same"

        out = self.root / "reports"
        with patch.object(companions, "PAIRS", {"sample": "xmqtt"}), \
                patch.object(companions, "execute", execute), patch.object(companions, "verify_inputs"):
            report = companions.check(self.xl, out, 60)
        self.assertEqual(len(set(self.work)), 2)
        self.assertEqual(list(out.iterdir()), [out / "results.json"])
        self.assertEqual(json.loads((out / "results.json").read_bytes()), report)
        self.assertEqual(set(report), {"sample", "sample_c"})

    def test_bad_output_removes_program_and_does_not_publish_success(self):
        out = self.root / "failed"

        def mismatch(command, folder, *args):
            (folder / "log.err").touch()
            return b"bad"

        with patch.object(http_c, "execute", mismatch):
            with self.assertRaisesRegex(ValueError, "JIT output differs"):
                http_c.check(self.xl, out)
        self.assertEqual(list(out.iterdir()), [])
