"""Verify that the vCard gate leaves only its small report."""
import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

import check_vcard_read_views as gate


class WorkspaceTests(unittest.TestCase):
    def setUp(self):
        area = tempfile.TemporaryDirectory()
        self.addCleanup(area.cleanup)
        self.root = Path(area.name).resolve()
        self.runtime = self.root / 'release' / ('win_x64' if sys.platform == 'win32' else 'linux_x64')
        example = self.runtime / 'examples/extlibs/vcard.xl'
        example.parent.mkdir(parents=True)
        example.touch()
        self.out = self.root / 'requested'
        self.seen = []

    def run_gate(self, *args, failure=None, break_report=False):
        def exercise(root, runtime, package, sources, options, work, report):
            self.seen.append(work)
            (work / 'temporary.o').write_bytes(b'object')
            (work / 'nested').mkdir()
            (work / 'nested/example.exe').write_bytes(b'program')
            if break_report:
                (self.out / 'results.json').mkdir()
            if failure:
                raise failure

        argv = ['check_vcard_read_views.py', '--runtime', str(self.runtime), *map(str, args)]
        with patch.object(gate, '__file__', str(self.root / 'tools/check_vcard_read_views.py')), \
                patch.object(sys, 'argv', argv), patch.object(gate, 'verify', exercise), \
                contextlib.redirect_stdout(io.StringIO()):
            gate.main()

    def test_default_success(self):
        self.run_gate()
        report, = (self.root / 'build/test').iterdir()
        self.assertTrue(report.name.endswith('.report.json'))
        self.assertTrue(json.loads(report.read_bytes())['passed'])
        self.assertFalse(self.seen[0].exists())

    def test_explicit_output_and_failed_or_cancelled_run(self):
        for i, error in enumerate((None, RuntimeError('compile failed'), KeyboardInterrupt())):
            with self.subTest(error=error):
                out = self.root / str(i)
                if error:
                    with self.assertRaises(type(error)):
                        self.run_gate('--out', out, failure=error)
                else:
                    self.run_gate('--out', out)
                self.assertEqual(list(out.iterdir()), [out / 'results.json'])
                summary = json.loads((out / 'results.json').read_bytes())
                self.assertEqual(summary['passed'], error is None)
                if error:
                    self.assertIn(type(error).__name__, summary['error'])
                self.assertFalse(self.seen[-1].exists())

    def test_report_write_failure(self):
        with self.assertRaises(OSError):
            self.run_gate('--out', self.out, break_report=True)
        self.assertFalse(self.seen[0].exists())

    def test_preexisting_directory_is_untouched(self):
        self.out.mkdir()
        marker = self.out / 'mine.o'
        marker.write_bytes(b'keep')
        with self.assertRaises(FileExistsError):
            self.run_gate('--out', self.out)
        self.assertEqual(marker.read_bytes(), b'keep')
        self.assertFalse(self.seen)


if __name__ == '__main__':
    unittest.main()
