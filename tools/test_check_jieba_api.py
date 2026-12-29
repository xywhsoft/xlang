"""Verify cleanup of one Jieba import probe, including failed probes."""
from pathlib import Path
import subprocess
import unittest
from unittest.mock import patch

import check_jieba_api as api


class StandaloneTest(unittest.TestCase):
    def build(self, command, **options):
        self.work = Path(command[-1]).parent
        self.assertEqual(options['env']['TMPDIR'], str(self.work))
        self.assertEqual(options['env']['XLANG_PACKAGE_PATH'], 'candidate')
        (self.work / 'partial.o').write_bytes(b'object')
        Path(command[-1]).write_bytes(b'compiled')

    def run_probe(self):
        return api.standalone(Path('tools/xl'), Path('candidate'), 'examples/cut.xl', 30)

    def test_success(self):
        with patch.object(api.subprocess, 'run', self.build), patch.object(api, 'symbols', return_value={'b', 'a'}):
            result = self.run_probe()
        self.assertEqual(result['imports'], ['a', 'b'])
        self.assertEqual(len(result['programSha256']), 64)
        self.assertFalse(self.work.exists())

    def test_compile_error(self):
        def fail(command, **options):
            self.build(command, **options)
            raise subprocess.CalledProcessError(1, command)

        with patch.object(api.subprocess, 'run', fail), self.assertRaises(subprocess.CalledProcessError):
            self.run_probe()
        self.assertFalse(self.work.exists())

    def test_symbol_error(self):
        with patch.object(api.subprocess, 'run', self.build), patch.object(api, 'symbols', side_effect=ValueError):
            with self.assertRaises(ValueError):
                self.run_probe()
        self.assertFalse(self.work.exists())
