import hashlib
import json
from pathlib import Path
import tempfile
import unittest

from check_extlib_verification_storage import child, verify


def store(path, value):
    data = json.dumps(value).encode()
    path.write_bytes(data)
    return hashlib.sha256(data).hexdigest()


class VerificationStorageTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory(prefix='xlang-ledgers-')
        self.addCleanup(folder.cleanup)
        self.base = Path(folder.name)
        self.root = self.base / 'proofs'
        records = self.root / 'run'
        records.mkdir(parents=True)
        self.index = self.base / 'index.json'
        self.metadata = records / 'report.json'
        self.original = self.base / 'example.xl'
        self.record = dict(
            verifiedRoot='D:/scratch/run', archivedAt='E:/packages/proofs/run',
            metadataSha256={'report.json': store(self.metadata, {'ok': True})},
            discardedBinaries={'check.exe': ['f' * 64, 123]},
            stagingDuplicates={'copy.xl': [store(self.original, 17), 2, 'E:/packages/example.xl']})
        self.entry = dict(before=self.record['verifiedRoot'], records=self.record['archivedAt'],
                          ledger='run.json', removedFiles=1, binaryBytes=123, stagingCopies=1, copyBytes=2)
        self.save()

    def save(self):
        self.entry['ledgerSha256'] = store(self.root / 'run.json', self.record)
        store(self.index, dict(schema='xlang-extlib-verification-storage-v1',
                               ledgerRoot='E:/packages/proofs', builds=[self.entry]))

    def test_relocated_records_without_build_directory(self):
        self.assertEqual(verify(self.index, self.root), (1, 1, 1, 1))

    def test_metadata_and_candidate_changes(self):
        store(self.metadata, {})
        with self.assertRaisesRegex(ValueError, 'Hash mismatch'):
            verify(self.index, self.root)
        store(self.metadata, {'ok': True})
        store(self.original, 18)
        with self.assertRaisesRegex(ValueError, 'Hash mismatch'):
            verify(self.index, self.root)

    def test_changed_ledger_and_wrong_counts(self):
        store(self.root / 'run.json', {})
        with self.assertRaisesRegex(ValueError, 'Hash mismatch'):
            verify(self.index, self.root)
        self.entry['binaryBytes'] = 124
        self.save()
        with self.assertRaisesRegex(ValueError, 'storage totals'):
            verify(self.index, self.root)

    def test_archive_members_are_relative(self):
        for name in ('../example.xl', '/example.xl', r'..\example.xl', 'C:/scratch', 'C:file', ''):
            with self.subTest(name=name), self.assertRaises(ValueError):
                child(self.root, name)


if __name__ == '__main__':
    unittest.main()
