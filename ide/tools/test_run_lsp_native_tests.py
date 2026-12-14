"""Deferred native verification must bind the entire build and clean up runtime aliases."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import run_lsp_native_tests as suite
from lsp_profile_inputs import digest, verify_native_runs


class NativeSuiteTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix='native-suite-')
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.enterContext(patch.object(suite, 'ROOT', self.root))
        self.runtime = self.root / 'release' / ('win_x64' if os.name == 'nt' else 'linux_x64')
        self.runtime.mkdir(parents=True)
        self.directory = self.root / 'build'
        self.directory.mkdir()
        self.output = self.root / 'results'
        self.metadata = self.directory / 'build-result.json'
        self.installed = self.runtime / 'xlangs.exe'
        self.installed.write_bytes(b'installed')
        self.source = self.root / 'original.c'
        self.source.write_bytes(b'source')
        obj = self.directory / 'original.o'
        obj.write_bytes(b'object')
        self.build = dict(status='passed', testsBuilt=True, testsRun=False, serverBuilt=True,
                          inputs={str(self.source): digest(self.source)}, objectOutputs={str(obj): digest(obj)},
                          outputs={}, commands=[])
        for name in ('model_decode_batch_test', 'workspace_edit_spool_fault_test', 'xlangs' if os.name == 'nt' else 'xlang-ls', 'xlang-analysis-core.a'):
            path = self.directory / (name + ('.exe' if os.name == 'nt' and not name.endswith('.a') else ''))
            path.write_bytes(name.encode())
            self.build['outputs'][path.name] = digest(path)
            if not name.endswith('.a'):
                self.build['commands'].append(['cc', str(obj), '-o', str(path)])
        self.metadata.write_text(json.dumps(self.build))

    def execute(self, run):
        with patch.object(suite.subprocess, 'run', side_effect=run):
            try:
                return suite.run(self.directory, self.output)
            finally:
                self.assertEqual(list(self.runtime.iterdir()), [self.installed])
                self.assertEqual(self.installed.read_bytes(), b'installed')

    def test_complete_private_runs(self):
        def run(argv, **options):
            alias = Path(argv[0])
            self.assertEqual(alias.parent, self.runtime)
            name = alias.read_text()
            work = options['cwd']
            self.assertEqual(work.parent, self.output)
            self.assertEqual(Path(options['env']['TMPDIR']), work / 'tmp')
            self.assertTrue(Path(argv[1]).is_dir())
            self.assertEqual(Path(argv[1]).parent, work)
            if name == 'model_decode_batch_test':
                self.assertEqual(Path(argv[2]).parent, work)
                options['stdout'].write(b'PASS batch')
            else:
                self.assertEqual(argv[2], '0')
                options['stdout'].write(b'spool passed: 42')
            return subprocess.CompletedProcess(argv, 0)

        result = self.execute(run)
        self.assertEqual(result['status'], 'passed')
        self.assertEqual(result['expected'], 2)
        self.assertEqual(result, json.loads((self.output / 'result.json').read_bytes()))
        verify_native_runs(self.build, self.directory, result)
        result['runs'][0]['completed'] = False
        with self.assertRaisesRegex(ValueError, 'completion'):
            verify_native_runs(self.build, self.directory, result)
        result['runs'][0]['completed'] = True
        self.metadata.write_text('{}')
        with self.assertRaisesRegex(ValueError, 'another build'):
            verify_native_runs(self.build, self.directory, result)

    def test_no_banner_and_nonzero_exit(self):
        def run(argv, **options):
            if argv[-1] == '0':
                options['stdout'].write(b'PASS')
                return subprocess.CompletedProcess(argv, 1)
            return subprocess.CompletedProcess(argv, 0)

        result = self.execute(run)
        self.assertEqual(result['status'], 'failed')
        self.assertEqual([row['passed'] for row in result['runs']], [False, False])

    def test_timeouts_preserve_evidence(self):
        result = self.execute(subprocess.TimeoutExpired('fixture', 30))
        self.assertEqual(result['status'], 'failed')
        self.assertEqual(len(result['runs']), 2)
        self.assertTrue(all(row['timedOut'] and row['exit'] is None for row in result['runs']))

    def test_missing_linked_fixture(self):
        del self.build['outputs'][next(iter(self.build['outputs']))]
        with self.assertRaisesRegex(ValueError, 'Linked programs'):
            suite.fixtures(self.build, self.directory)

    def test_changed_input_prevents_success(self):
        def run(argv, **options):
            self.source.write_bytes(b'changed')
            options['stdout'].write(b'PASS')
            return subprocess.CompletedProcess(argv, 0)

        with self.assertRaisesRegex(ValueError, 'material changed'):
            self.execute(run)
        self.assertEqual(json.loads((self.output / 'result.json').read_bytes())['status'], 'failed')

    def test_no_evidence_in_release_or_build(self):
        for root in (self.runtime, self.directory):
            with self.assertRaisesRegex(ValueError, 'fresh evidence'):
                suite.run(self.directory, root / 'logs')


if __name__ == '__main__':
    unittest.main()
