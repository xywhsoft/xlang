"""Test the portable Windows example bundle without the runtime binaries."""

import json
from pathlib import Path
import re
import tempfile
import unittest
import zipfile

if __package__:
    from . import assemble_extlib_windows_examples as bundle
else:
    import assemble_extlib_windows_examples as bundle


class WindowsExamplesTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        target = Path(temp.name)
        self.root = target / 'extlibs'
        self.zip = target / 'examples.zip'
        index = bundle.index
        progress = (index.ROOT / 'docs/extlib-api-parity.md').read_text(encoding='utf-8')
        self.report = json.loads((index.ROOT / index.REPORT.search(progress)[1]).read_bytes())
        rows = index.classify(self.report)
        for name, record in self.report['individualWindowsSuites']['packages'].items():
            package = self.root / name
            (package / 'examples').mkdir(parents=True)
            (package / 'xlang.package.json').write_text('{}', encoding='utf-8')
            (package / 'README.md').write_text(name, encoding='utf-8')
            for path in rows:
                if path.startswith(name + '/'):
                    (self.root / path).write_text(path, encoding='utf-8')
            files = index.package_files(package)
            record.update(manifest=files['xlang.package.json'], treeFiles=len(files),
                          treeSha256=index.tree_hash(files))

    def test_reproducible_archive_and_relative_links(self):
        first = bundle.build(self.zip, self.root, self.report)
        self.assertEqual(first, bundle.build(self.zip.with_suffix('.second.zip'), self.root, self.report))
        with zipfile.ZipFile(self.zip) as archive:
            links = re.findall(r'\]\((extlibs/[^)]+)\)', archive.read('README.md').decode())
            self.assertEqual(len(links), self.report['checkedExamples'] + len(bundle.index.LABELS))
            self.assertTrue(set(links) <= set(archive.namelist()))
            self.assertEqual(archive.read('pick_list.xl'), bundle.pick_list())
            self.assertIn(b'(pick_list.xl)', archive.read('README.md'))
        with self.assertRaises(FileExistsError):
            bundle.build(self.zip, self.root, self.report)
        self.assertEqual(first, bundle.verify_zip(self.zip, self.report))

    def test_tampered_readme_and_extra_file(self):
        path = self.root / 'yaml/README.md'
        path.write_bytes(b'changed')
        with self.assertRaisesRegex(ValueError, 'Package mismatch'):
            bundle.build(self.zip, self.root, self.report)
        self.assertFalse(self.zip.exists())
        path.write_bytes(b'yaml')
        bundle.build(self.zip, self.root, self.report)
        with zipfile.ZipFile(self.zip, 'a') as archive:
            bundle.archive_file(archive, 'extlibs/yaml/extra.dll', b'unverified')
        with self.assertRaisesRegex(ValueError, 'Package mismatch'):
            bundle.verify_zip(self.zip, self.report)

    def test_refuse_in_tree_output_and_case_collisions(self):
        with self.assertRaisesRegex(ValueError, 'outside'):
            bundle.build(self.root / 'examples.zip', self.root, self.report)
        bundle.build(self.zip, self.root, self.report)
        with zipfile.ZipFile(self.zip, 'a') as archive:
            bundle.archive_file(archive, 'readme.md', b'duplicate')
        with self.assertRaisesRegex(ValueError, 'Duplicate'):
            bundle.verify_zip(self.zip, self.report)


if __name__ == '__main__':
    unittest.main()
