"""Regression tests for the YAML API map and its optional qualification checks."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from check_yaml_mapping import BINDING, MAPPING, api_names, check_receipt, digest, review


class MappingTest(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.data = MAPPING.read_text(encoding='utf-8')

    def changed(self, old, new):
        self.assertIn(old, self.data)
        path = self.root / 'map.md'
        path.write_text(self.data.replace(old, new, 1), encoding='utf-8')
        return review(path, BINDING)

    def test_inventory(self):
        names, methods, tests, counts, groups = review(MAPPING, BINDING)
        self.assertEqual(513, len(names))
        self.assertEqual(sum(counts.values()), len(names))
        self.assertGreater(groups, 1)
        self.assertIn('Document.display', methods)
        self.assertIn('test/allocation_failures.c', tests)

    def test_methods_belong_to_exported_classes(self):
        src = self.root / 'src'
        src.mkdir()
        (src / 'api.xl').write_text('export class Visible\n    func first()\n    end\n'
                                    '    private func hidden()\n    end\nend\n'
                                    'class Internal\n    func second()\n    end\nend\n'
                                    'export func top()\nend\n', encoding='utf-8')
        self.assertEqual({'Visible.first', 'top'}, api_names(self.root))

    def test_missing_and_duplicate_declarations(self):
        with self.assertRaisesRegex(ValueError, 'Duplicate'):
            self.changed('`fy_align_alloc`', '`fy_align_free`')
        with self.assertRaisesRegex(ValueError, 'pinned'):
            self.changed('`fy_align_free`', '')

    def test_zero_count_is_checked(self):
        fields = next(row for row in self.data.splitlines() if row.startswith('| 缺口 |')).split('|')
        self.assertEqual('0', fields[2].strip())
        with self.assertRaisesRegex(ValueError, 'summary differs'):
            self.changed('| 缺口 | 0 |', '| 缺口 | 1 |')

    def test_missing_entry_or_test(self):
        with self.assertRaisesRegex(ValueError, 'Unknown public'):
            self.changed('`ByteArena.aligned`', '`ByteArena.absent`')
        with self.assertRaisesRegex(ValueError, 'Invalid test'):
            self.changed('test/aligned_arena.xl', 'test/absent.xl')
        with self.assertRaisesRegex(ValueError, 'No call named'):
            self.changed('`ByteArena.aligned`', '`Reader.resetFd`')

    def test_runtime_identity_and_fixture_separation(self):
        for name in ('src', 'native', 'include'):
            (self.root / name).mkdir()
        path = self.root / 'receipt.json'
        for platform, names in (('win_x64', ('xl.exe', 'xl.dll', 'xlc.dll')),
                                ('linux_x64', ('xl', 'libxl.so', 'libxlc.so'))):
            with self.subTest(platform=platform):
                for name in names:
                    (self.root / name).write_bytes(name.encode())
                hashes = {name: digest(name.encode()) for name in names}
                data = dict(package='yaml', platform=platform, packageVersion='test',
                            source_sha256={}, native_test_sha256={}, results=[], runtime_sha256=hashes)
                path.write_text(json.dumps(data), encoding='utf-8')
                self.assertEqual((platform, 'test'), check_receipt(path, self.root, set(), self.root))
                (self.root / names[-1]).write_bytes(b'new compiler')
                with self.assertRaisesRegex(ValueError, 'changed YAML test runtime'):
                    check_receipt(path, self.root, set(), self.root)
                hashes['route_files.yaml'] = hashes.pop(names[-1])
                path.write_text(json.dumps(data), encoding='utf-8')
                with self.assertRaisesRegex(ValueError, 'Expected exactly'):
                    check_receipt(path, self.root, set(), self.root)
                self.assertEqual((platform, 'test'), check_receipt(path, self.root, set()))

    def test_qualification_rejects_stale_and_partial_results(self):
        for name in ('src', 'native', 'include', 'test'):
            (self.root / name).mkdir()
        path = self.root / 'receipt.json'
        source = self.root / 'test/pipe.xl'
        source.write_bytes(b'fixture')
        record = {'case': 'test/pipe.xl', 'check': True, 'jit': True, 'aot': False}
        data = dict(package='yaml', platform='win_x64', packageVersion='test',
                    source_sha256={record['case']: digest(source.read_bytes())},
                    native_test_sha256={}, results=[record])
        path.write_text(json.dumps(data), encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'Incomplete'):
            check_receipt(path, self.root, {record['case']})
        record['aot'] = True
        path.write_text(json.dumps(data), encoding='utf-8')
        self.assertEqual(('win_x64', 'test'), check_receipt(path, self.root, {record['case']}))
        source.write_bytes(b'changed')
        with self.assertRaisesRegex(ValueError, 'Stale'):
            check_receipt(path, self.root, {record['case']})


if __name__ == '__main__':
    unittest.main()
