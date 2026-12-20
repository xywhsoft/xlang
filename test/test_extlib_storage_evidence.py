"""The Windows storage startup check cannot stand in for a guest disk inquiry."""
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from assemble_extlib_candidates import digest, example_index, examples_for, verified_hashes


CASE = 'examples/storage_inquiry.xl'
MAIN = 'examples/logging.xl'
MODES = dict(check=True, jit=True, aot=True)


class StorageEvidence(unittest.TestCase):
    def setUp(self):
        libraries = {'xlang_libusb.dll': digest(b'bridge'), 'libusb-1.0.dll': digest(b'vendor')}
        manifest = dict(name='libusb', version='2.19.0', artifact={'xlSources': []},
                        links=[], loadlibs=[], coverage={'tests': [MAIN]},
                        native=dict(platform='win_x64', loadName='xlang_libusb.dll',
                                    sha256=libraries['xlang_libusb.dll']))
        self.files = {'xlang.package.json': json.dumps(manifest).encode(), MAIN: b'log', CASE: b'query',
                      'native/xlang_libusb.dll': b'bridge', 'native/libusb-1.0.dll': b'vendor'}
        receipt = dict(manifest_sha256=digest(self.files['xlang.package.json']), native_sha256=libraries,
                       results=[dict(case=MAIN, **MODES)], source_sha256={MAIN: digest(self.files[MAIN])})
        self.guard = dict(scope='storage-startup-only', cases=[CASE], **MODES,
                          sha256={k: digest(v) for k, v in self.files.items() if k != MAIN})
        self.guest = dict(cases=[CASE], storage=dict(serial='XLANG-LAB-01'), **MODES,
                          sha256={CASE: digest(self.files[CASE])})
        self.windows = dict(storageGuard=self.guard, receipt=receipt,
                            fixture=dict(cases=[], source_sha256={}, **MODES))
        self.report = dict(qualification=dict(win_x64=self.windows, linux_x64=dict(qemu=self.guest)))

    def assemble(self):
        checked = verified_hashes('libusb', 'win_x64', {'version': '2.19.0'}, self.report,
                                  self.files, self.files.__getitem__)
        return examples_for('libusb', 'win_x64', self.report, self.files, checked, self.files.__getitem__)

    def test_separate_labels(self):
        examples = self.assemble()
        self.assertEqual(examples[MAIN]['suite'], 'main')
        self.assertEqual(examples[CASE]['suite'], 'storage-startup-only')
        with tempfile.TemporaryDirectory() as folder:
            index = Path(folder) / 'EXAMPLES.md'
            example_index(index, 'win_x64', {'libusb': examples})
            self.assertIn('仅验证未指定 QEMU 时退出', index.read_text(encoding='utf-8'))

    def test_linux_storage_uses_its_own_device_label(self):
        linux = self.report['qualification']['linux_x64']
        linux.update(receipt=dict(results=[dict(case=MAIN, **MODES)]),
                     fixture=dict(cases=[], **MODES))
        members = {k: self.files[k] for k in (CASE, MAIN)}
        examples = examples_for('libusb', 'linux_x64', self.report, members, members, members.__getitem__)
        self.assertEqual(examples[CASE]['suite'], 'qemu-storage')
        del self.guest['storage']
        with self.assertRaises(ValueError):
            examples_for('libusb', 'linux_x64', self.report, members, members, members.__getitem__)

    def test_requires_both_platforms(self):
        for suite in self.guard, self.guest:
            for mode in MODES:
                suite[mode] = False
                with self.assertRaises(ValueError):
                    self.assemble()
                suite[mode] = True
        del self.windows['storageGuard']
        with self.assertRaises(ValueError):
            self.assemble()

    def test_requires_identical_example_and_matching_bridge(self):
        for key in CASE, 'native/xlang_libusb.dll', 'xlang.package.json':
            with self.subTest(key=key):
                previous = self.guard['sha256'][key]
                self.guard['sha256'][key] = digest(b'changed')
                with self.assertRaises(ValueError):
                    self.assemble()
                self.guard['sha256'][key] = previous

    def test_rejects_unrelated_devices_or_cases(self):
        self.guest['storage']['serial'] = 'another-device'
        with self.assertRaises(ValueError):
            self.assemble()
        self.guest['storage']['serial'] = 'XLANG-LAB-01'
        self.guard['cases'].append(MAIN)
        with self.assertRaises(ValueError):
            self.assemble()


if __name__ == '__main__':
    unittest.main()
