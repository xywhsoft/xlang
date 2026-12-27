"""Check candidate dependencies and evidence for packaged test entry points."""

import json
import unittest

if __package__:
    from .assemble_extlib_candidates import check_test_programs, digest, examples_for, verified_hashes
    from .libusb_storage_evidence import INQUIRY_SCENARIOS, INQUIRY_SOURCE
else:
    from assemble_extlib_candidates import check_test_programs, digest, examples_for, verified_hashes
    from libusb_storage_evidence import INQUIRY_SCENARIOS, INQUIRY_SOURCE


class PackageLinksTest(unittest.TestCase):
    def verify(self, name='sciter', platform='win_x64', link='user32', load=False, source=False,
               extra=None, declared=False, hashed=False, executed=False):
        files = {'native/bridge': b'native test double', 'test/run.xl': b'func main(...) end'}
        manifest = dict(name=name, version='test', native=dict(
            platform=platform, loadName='bridge', sha256=digest(files['native/bridge'])),
            links=['native/bridge', link], loadlibs=[link] if load else [],
            artifact=dict(xlSources=[link] if source else []), coverage=dict(tests=['test/run.xl']))
        if extra is not None:
            files['test/new.xl'] = extra
        if declared:
            manifest['coverage']['tests'].append('test/new.xl')
        files['xlang.package.json'] = json.dumps(manifest).encode()
        receipt = dict(manifest_sha256=digest(files['xlang.package.json']),
                       native_sha256={'bridge': digest(files['native/bridge'])},
                       source_sha256={'test/run.xl': digest(files['test/run.xl'])},
                       results=[dict(case='test/run.xl', check=True, jit=True, aot=True)])
        if hashed:
            receipt['source_sha256']['test/new.xl'] = digest(extra)
        if executed:
            receipt['results'].append(dict(case='test/new.xl', check=True, jit=True, aot=True))
        report = {'qualification': {platform: {'receipt': receipt}}}
        return verified_hashes(name, platform, {'version': 'test'}, report, files, files.__getitem__)

    def test_outdated_runner_cannot_drop_packaged_entry_points(self):
        program = b'\xef\xbb\xbf  export func main(...) end\r\n'
        for declared in (True, False):
            for hashed, executed in ((False, False), (True, False), (False, True)):
                with self.subTest(declared=declared, hashed=hashed, executed=executed):
                    with self.assertRaisesRegex(ValueError, r'Missing test evidence.*test/new\.xl'):
                        self.verify(name='mongodb', link='native/bridge', extra=program,
                                    declared=declared, hashed=hashed, executed=executed)
        verified = self.verify(name='mongodb', link='native/bridge', extra=program,
                               declared=True, hashed=True, executed=True)
        self.assertEqual(verified['test/new.xl'], digest(program))

    def test_imported_test_helpers_do_not_require_standalone_runs(self):
        helper = b'// func main(...) end\nexport func mainCheck() end\n'
        self.assertNotIn('test/new.xl', self.verify(extra=helper))
        with self.assertRaisesRegex(ValueError, 'Missing test evidence'):
            self.verify(extra=helper, declared=True, hashed=True)

    def test_system_import_library_is_not_a_package_file(self):
        self.assertEqual(set(self.verify()), {'native/bridge', 'test/run.xl', 'xlang.package.json'})

    def test_user32_is_only_a_link_for_windows_sciter(self):
        for changed in (dict(name='pdf'), dict(platform='linux_x64'), dict(link='native/user32'),
                        dict(link='user32.dll'), dict(link='unverified'), dict(load=True), dict(source=True)):
            with self.subTest(changed=changed), self.assertRaisesRegex(ValueError, 'Unverified package code'):
                self.verify(**changed)


class SupplementalTest(unittest.TestCase):
    def check(self, name, path, suite, *, selected=False, primary=(), checked=False):
        data = {path: b'func main(...) end'}
        hashes = {'xlang.package.json': 'manifest'}
        if checked:
            hashes[path] = digest(data[path])
        check_test_programs(name, 'win_x64', suite, primary, {path} if selected else set(),
                            data, hashes, data.__getitem__)
        return hashes

    def test_provider_requires_three_modes_for_the_matching_package(self):
        path = 'test/leveldb_providers.xl'
        probe = dict(check=True, jit=True, aot=True, manifest_sha256='manifest',
                     input_sha256={'leveldb_providers.xl': 'source'})
        self.check('leveldb', path, dict(providers=probe), checked=True)
        for change in (dict(aot=False), dict(manifest_sha256='old'), dict(input_sha256={})):
            with self.subTest(change=change), self.assertRaises(ValueError):
                self.check('leveldb', path, dict(providers={**probe, **change}), checked=True)

    def test_host_results_are_checked_and_hashed(self):
        path = 'test/hosted.xl'
        row = dict(case=path, check=True, jit=True, aot=True)
        host = dict(manifest_sha256='manifest', inputs={path: 'host'}, results=[row])
        self.assertEqual(self.check('webview', path, dict(host=host), primary=[path])[path], 'host')
        for change in (dict(inputs={}), dict(manifest_sha256='old'), dict(results=[dict(row, jit=False)])):
            with self.subTest(change=change), self.assertRaises(ValueError):
                self.check('webview', path, dict(host={**host, **change}), primary=[path])
        with self.assertRaises(ValueError):
            self.check('webview', path, dict(host=host))
        with self.assertRaises(ValueError):
            self.check('webview', path, dict(host=host), primary=[path], checked=True)

    def test_device_only_probes_are_not_automatic_passes(self):
        probe = 'test/qemu_tablet.xl'
        suite = dict(fixture=dict(cases=[]))
        self.assertNotIn(probe, self.check('libusb', probe, suite))
        with self.assertRaises(ValueError):
            self.check('libusb', probe, suite, selected=True)
        with self.assertRaises(ValueError):
            self.check('libusb', 'test/qemu_new.xl', suite)
        suite.update(qemu=dict(cases=[probe]))
        with self.assertRaises(ValueError):
            self.check('libusb', probe, suite)
        self.check('libusb', probe, suite, selected=True, checked=True)


class StorageInquiryTest(unittest.TestCase):
    def test_guard_simulation_and_guest_stay_distinct(self):
        code = {INQUIRY_SOURCE: b'func main(...) end'}
        fixture = dict(cases=[], source_sha256={INQUIRY_SOURCE: digest(code[INQUIRY_SOURCE])})
        usb = dict(fixture=fixture, results=[dict(case='test/run.xl', check=True, jit=True, aot=True)])
        report = dict(qualification={'win_x64': usb, 'linux_x64': usb})

        def category(platform):
            result = examples_for('libusb', platform, report, code, code, code.__getitem__)
            return result[INQUIRY_SOURCE]['suite']

        usb['storageGuard'] = dict(cases=[INQUIRY_SOURCE])
        self.assertEqual(category('win_x64'), 'storage-startup-only')
        fixture['cases'].append(INQUIRY_SOURCE)
        with self.assertRaisesRegex(ValueError, 'inquiry evidence'):
            category('win_x64')
        fixture['cases'].clear()
        fixture['storageInquiry'] = dict(
            case=INQUIRY_SOURCE, scope='simulated-usb', sha256=digest(code[INQUIRY_SOURCE]),
            check=True, jit=True, aot=True, scenarios={
                name: dict(releasedAfter=phase, error=error)
                for name, (phase, error) in INQUIRY_SCENARIOS.items()})
        self.assertEqual(category('win_x64'), 'simulated-usb')
        del usb['storageGuard']
        usb['qemu'] = dict(cases=[INQUIRY_SOURCE], storage=dict(serial='XLANG-LAB-01'))
        self.assertEqual(category('linux_x64'), 'qemu-storage')
        fixture['storageInquiry']['aot'] = False
        with self.assertRaisesRegex(ValueError, 'inquiry evidence'):
            category('linux_x64')
        fixture['storageInquiry']['aot'] = True
        del fixture['storageInquiry']['scenarios']['timeout']
        with self.assertRaisesRegex(ValueError, 'inquiry evidence'):
            category('win_x64')


if __name__ == '__main__':
    unittest.main()
