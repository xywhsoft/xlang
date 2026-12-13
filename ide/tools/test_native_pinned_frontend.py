"""Regression checks for offline compiler recovery. Run in a full checkout."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import native_pinned_frontend as pinned


REPO = Path(__file__).resolve().parents[2]
PROFILE = pinned.profile


class PinnedFrontendTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.output = self.root / '源码 inputs'

    def assert_clean_failure(self):
        self.assertFalse(self.output.exists())
        self.assertFalse(list(self.root.glob('lsp-git-*')))

    def test_every_input_matches_and_receipt_survives_cleanup(self):
        frontend, info = pinned.prepare(REPO, self.output)
        revision = PROFILE.CURRENCY_RECORD['engineSourceRevision']
        self.assertEqual(frontend, self.output)
        self.assertEqual(info['sourceRevision'], PROFILE.CURRENCY_REVISION)
        self.assertEqual(info['sourceRoot'], 'git:' + revision)
        self.assertEqual(info['engineSourceRevision'], revision)
        self.assertEqual(info['sdkPatchSha256'], pinned.SDK_PATCH_SHA256)
        self.assertFalse(list(self.root.glob('lsp-git-*')))
        self.assertEqual({p.relative_to(frontend).as_posix(): PROFILE.sha(p)
                          for p in frontend.rglob('*') if p.is_file()}, PROFILE.CURRENCY_PINS)
        self.assertIs(PROFILE.pins_for(frontend), PROFILE.CURRENCY_PINS)
        for name, digest in info['originalInputs'].items():
            self.assertEqual(PROFILE.sha(name), digest, name)
        for name, digest in PROFILE.CURRENCY_PINS.items():
            self.assertEqual(info['originalInputs'][str(frontend / name)], digest)
        for row in info['transformations']:
            self.assertTrue(row['source'].startswith('git:' + revision + ':'))

    def test_missing_history_is_actionable(self):
        empty = self.root / 'empty'
        subprocess.run(['git', 'init', '-q', str(empty)], check=True)
        with self.assertRaisesRegex(ValueError, '--frontend-root'):
            pinned.prepare(empty, self.output)
        self.assert_clean_failure()

    def test_patch_hash_is_required_before_extraction(self):
        delta = self.root / 'other.patch'
        delta.write_bytes(pinned.SDK_PATCH.read_bytes() + b'\n')
        with patch.object(pinned, 'SDK_PATCH', delta), patch.object(pinned, 'extract') as extract:
            with self.assertRaisesRegex(ValueError, 'patch changed'):
                pinned.prepare(REPO, self.output)
            extract.assert_not_called()
        self.assert_clean_failure()

    def test_missing_patch_is_actionable(self):
        with patch.object(pinned, 'SDK_PATCH', self.root / 'missing.patch'):
            with self.assertRaisesRegex(ValueError, 'Cannot read pinned.*missing.patch'):
                pinned.prepare(REPO, self.output)
        self.assert_clean_failure()

    def test_successful_patch_still_requires_approved_header_bytes(self):
        delta = self.root / 'incorrect.patch'
        data = pinned.SDK_PATCH.read_bytes().replace(b'+ * Stop creating/', b'+ * Changed creating/', 1)
        digest = hashlib.sha256(data).hexdigest()
        self.assertNotEqual(digest, pinned.SDK_PATCH_SHA256)
        delta.write_bytes(data)
        with patch.object(pinned, 'SDK_PATCH', delta), patch.object(pinned, 'SDK_PATCH_SHA256', digest):
            with self.assertRaisesRegex(ValueError, 'dependency changed: release/include/xl.h'):
                pinned.prepare(REPO, self.output)
        self.assert_clean_failure()

    def test_mixed_engine_is_rejected(self):
        extract = pinned.extract

        def mixed_engine(repo, folder, delta):
            extract(repo, folder, delta)
            (folder / 'src/parser/xl6_parser.c').write_bytes(b'/* wrong parser */')

        with patch.object(pinned, 'extract', mixed_engine):
            with self.assertRaisesRegex(ValueError, 'dependency changed: src/parser/xl6_parser.c'):
                pinned.prepare(REPO, self.output)
        self.assert_clean_failure()

    def test_existing_build_is_preserved(self):
        self.output.mkdir()
        marker = self.output / 'marker'
        marker.write_text('keep')
        with self.assertRaisesRegex(ValueError, 'already exists'):
            pinned.prepare(REPO, self.output)
        self.assertEqual(marker.read_text(), 'keep')

    def test_explicit_frontend_cannot_be_overridden(self):
        command = [sys.executable, '-B', str(REPO / 'ide/tools/build_lsp_core.py'),
                   '--pinned-frontend', '--frontend-root', str(REPO), '--output', str(self.output)]
        result = subprocess.run(command, capture_output=True, timeout=30)
        self.assertEqual(result.returncode, 2)
        self.assertIn(b'--frontend-root', result.stderr)
        self.assertIn(b'--pinned-frontend', result.stderr)
        self.assert_clean_failure()

    @unittest.skipUnless(os.name == 'nt', 'Windows IDE build')
    def test_ide_rejects_conflicts_before_sdk_checks_or_publication(self):
        # Never exercise argument rejection against the installed release.
        tools = self.root / 'ide/tools'
        tools.mkdir(parents=True)
        script = tools / 'build.ps1'
        shutil.copyfile(REPO / 'ide/tools/build.ps1', script)
        base = ['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
                str(script), '-PinnedFrontend', '-ReleaseDirectory', str(self.output)]
        for args, diagnostic in [
                (['-FrontendRoot', str(self.root)], b'PinnedFrontend cannot be combined'),
                (['-GuiOnly'], b'PinnedFrontend cannot be combined'),
                (['-CandidateOnly', '-Tests'], b'The pinned candidate build')]:
            with self.subTest(args=args):
                result = subprocess.run(base + args, capture_output=True, cwd=self.root, timeout=30)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(diagnostic, result.stderr)
                self.assertFalse((self.root / 'ide/build').exists())
                self.assert_clean_failure()


if __name__ == '__main__':
    unittest.main()
