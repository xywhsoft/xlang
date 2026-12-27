"""Regression checks for the example guide and Windows evidence categories."""

import hashlib
import json
from pathlib import Path
import tempfile
import unittest

if __package__:
    from . import check_extlib_example_index as index
    from .libusb_storage_evidence import INQUIRY_SCENARIOS
else:
    import check_extlib_example_index as index
    from libusb_storage_evidence import INQUIRY_SCENARIOS


class ExampleIndexTests(unittest.TestCase):
    def setUp(self):
        progress = (index.ROOT / 'docs/extlib-api-parity.md').read_text(encoding='utf-8')
        self.path = index.REPORT.search(progress)[1]
        self.report = json.loads((index.ROOT / self.path).read_bytes())
        self.regular = self.report['individualWindowsSuites']

    def test_current_guide(self):
        self.assertEqual(index.verify(), (self.report['checkedExamples'], len(self.report['offline'])))
        rows = index.classify(self.report)
        self.assertEqual(rows['rocksdb/examples/basic.xl'][3], rows['leveldb/examples/basic.xl'][3])
        kind = 3 if 'windowsStartupOnly' in self.report else 2
        self.assertEqual(rows['libusb/examples/storage_inquiry.xl'][2], kind)

    def test_storage_scenarios_qualify_one_example(self):
        simulated = self.report['additionalSimulatedDeviceExamples']
        if 'windowsStartupOnly' in self.report:
            guard = self.report.pop('windowsStartupOnly')
            self.report['windowsStorageGuard'] = guard
            simulated['examples'].append(guard['source'])
            simulated['storageInquiry'] = dict(
                case=index.INQUIRY_SOURCE, scope='simulated-usb', sha256=guard['sha256'],
                check=True, jit=True, aot=True, scenarios={
                    name: dict(releasedAfter=phase, error=error)
                    for name, (phase, error) in INQUIRY_SCENARIOS.items()})
        guard = self.report['windowsStorageGuard']
        evidence = simulated['storageInquiry']
        rows = index.classify(self.report)
        self.assertEqual(rows[guard['source']][2], 2)
        self.assertEqual(len(rows), self.report['checkedExamples'])
        self.assertEqual(len(evidence['scenarios']), 14)
        evidence['scenarios']['residue']['releasedAfter'] = 'command'
        with self.assertRaisesRegex(ValueError, 'inquiry evidence'):
            index.classify(self.report)
        evidence['scenarios']['residue']['releasedAfter'] = 'status'
        evidence['sha256'] = '0' * 64
        with self.assertRaisesRegex(ValueError, 'inquiry evidence'):
            index.classify(self.report)

    def test_simulator_overlap(self):
        case = self.report['additionalSimulatedDeviceExamples']['examples'][0].split('/', 1)[1]
        package = self.regular['packages']['libusb']
        package['examples'].append(case)
        self.regular['examples'] += 1
        with self.assertRaisesRegex(ValueError, 'Overlapping examples'):
            index.classify(self.report)

    def test_invalid_source(self):
        self.regular['packages']['yaml']['examples'][0] = 'examples/../bad.xl'
        with self.assertRaisesRegex(ValueError, 'Invalid example path'):
            index.classify(self.report)

    def test_offline_requires_both_modes(self):
        next(iter(self.report['offline'].values()))['aot'] = False
        with self.assertRaisesRegex(ValueError, 'Unverified offline'):
            index.classify(self.report)

    def test_totals_and_version(self):
        self.regular['casesIncludingTests'] -= 1
        with self.assertRaisesRegex(ValueError, 'Individual suite count'):
            index.classify(self.report)
        self.regular['casesIncludingTests'] += 1
        self.regular['packages']['yaml']['version'] = '0.0.1'
        guide = (index.ROOT / 'docs/extlib-examples.md').read_text(encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'Guide example or version'):
            index.render(index.ROOT, self.path, self.report, guide)

    def test_package_bytes_and_paths(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            (folder / 'xlang.package.json').write_bytes(b'{}')
            (folder / 'resources').mkdir()
            data = folder / 'resources/词典'
            data.write_bytes(b'\x00\xff')
            manifest = hashlib.sha256(b'{}').hexdigest()
            content = hashlib.sha256(b'\x00\xff').hexdigest()
            encoded = r'{"resources/\u8bcd\u5178":"' + content + '","xlang.package.json":"' + manifest + '"}'
            record = {'manifest': manifest, 'treeFiles': 2,
                      'treeSha256': hashlib.sha256(encoded.encode('ascii')).hexdigest()}
            index.verify_tree(folder, record)
            data.write_bytes(b'\x00\xfe')
            with self.assertRaisesRegex(ValueError, 'Candidate files differ'):
                index.verify_tree(folder, record)
            data.write_bytes(b'\x00\xff')
            data.rename(data.with_name('moved'))
            with self.assertRaisesRegex(ValueError, 'Candidate files differ'):
                index.verify_tree(folder, record)
            (folder / 'xlang.package.json').write_bytes(b'{ }')
            with self.assertRaisesRegex(ValueError, 'Manifest mismatch'):
                index.verify_tree(folder, record)

    def test_missing_candidate(self):
        with tempfile.TemporaryDirectory() as directory:
            with self.assertRaisesRegex(ValueError, 'Expected a candidate package'):
                index.verify_tree(Path(directory) / 'missing', {})

    def test_duplicate_keys(self):
        with self.assertRaisesRegex(ValueError, 'Duplicate JSON key'):
            json.loads('{"x":1,"x":2}', object_pairs_hook=index.unique)


if __name__ == '__main__':
    unittest.main()
