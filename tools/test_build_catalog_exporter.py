"""Exercise catalog build provenance without depending on a particular C compiler."""

import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'ide/tools'))
try:
    import build_catalog_exporter as exporter
finally:
    sys.path.pop(0)


class FrontendInputs(unittest.TestCase):
    def setUp(self):
        owned = TemporaryDirectory()
        self.addCleanup(owned.cleanup)
        self.root = Path(owned.name).resolve()
        self.release = self.root / 'sdk'
        self.compiler = self.root / 'compiler'
        self.out = self.root / 'out'
        self.fragment = self.root / 'src/preprocess/xl6_pp_expand.inc'
        self.runtime = self.release / ('xlc.dll' if sys.platform == 'win32' else 'libxlc.so')
        for path in [*(self.root / name for name in exporter.SOURCES),
                     self.compiler, self.runtime, self.root / 'lib/xrt/xrt.h',
                     self.root / 'lib/xruntime/xruntime.h', self.root / 'src/lexer/lexer.h',
                     self.release / 'include/xrt.h', self.fragment,
                     self.root / 'src/preprocess/xl6_preprocess.inc']:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b'input')

    def build(self, during_link=None):
        def compile_source(argv, **kwargs):
            output = Path(argv[argv.index('-o') + 1])
            output.write_bytes(b'compiled')
            if during_link and '-c' not in argv:
                during_link()
            return subprocess.CompletedProcess(argv, 0, b'', b'')

        with patch.object(exporter.subprocess, 'run', side_effect=compile_source):
            return exporter.build(self.root, self.out, self.compiler, self.release)

    def test_includes_and_headers_in_report(self):
        _, report = self.build()
        self.assertEqual('passed', report['status'])
        for name in ['src/preprocess/xl6_preprocess.inc', 'src/preprocess/xl6_pp_expand.inc',
                     'src/lexer/lexer.h', 'sdk/include/xrt.h', exporter.SOURCES[0]]:
            path = self.root / name
            self.assertEqual(exporter.sha(path), report['inputs'][str(path)])

    def test_reject_changed_fragment(self):
        with self.assertRaisesRegex(ValueError, 'inputs changed'):
            self.build(lambda: self.fragment.write_bytes(b'changed'))
        report = json.loads((self.out / 'build-report.json').read_bytes())
        self.assertNotEqual('passed', report['status'])

    def test_reject_added_fragment(self):
        with self.assertRaisesRegex(ValueError, 'inputs changed'):
            self.build(lambda: self.fragment.with_name('extra.inc').write_bytes(b'new'))

    def test_reject_missing_fragment_after_compile(self):
        with self.assertRaisesRegex(ValueError, 'inputs changed'):
            self.build(self.fragment.unlink)


if __name__ == '__main__':
    unittest.main()
