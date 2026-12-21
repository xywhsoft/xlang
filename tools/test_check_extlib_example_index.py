"""Regression checks for the example guide and Windows evidence categories."""

import json
import unittest

if __package__:
    from . import check_extlib_example_index as index
else:
    import check_extlib_example_index as index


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
        self.assertEqual(rows['libusb/examples/storage_inquiry.xl'][2], 3)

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

    def test_duplicate_keys(self):
        with self.assertRaisesRegex(ValueError, 'Duplicate JSON key'):
            json.loads('{"x":1,"x":2}', object_pairs_hook=index.unique)


if __name__ == '__main__':
    unittest.main()
