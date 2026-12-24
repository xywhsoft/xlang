"""Check the distinction between system import libraries and package files."""

import json
import unittest

if __package__:
    from .assemble_extlib_candidates import digest, verified_hashes
else:
    from assemble_extlib_candidates import digest, verified_hashes


class PackageLinksTest(unittest.TestCase):
    def verify(self, name='sciter', platform='win_x64', link='user32', load=False, source=False):
        files = {'native/bridge': b'native test double', 'test/run.xl': b'func main(...) end'}
        manifest = dict(name=name, version='test', native=dict(
            platform=platform, loadName='bridge', sha256=digest(files['native/bridge'])),
            links=['native/bridge', link], loadlibs=[link] if load else [],
            artifact=dict(xlSources=[link] if source else []), coverage=dict(tests=['test/run.xl']))
        files['xlang.package.json'] = json.dumps(manifest).encode()
        receipt = dict(manifest_sha256=digest(files['xlang.package.json']),
                       native_sha256={'bridge': digest(files['native/bridge'])},
                       source_sha256={'test/run.xl': digest(files['test/run.xl'])},
                       results=[dict(case='test/run.xl', check=True, jit=True, aot=True)])
        report = {'qualification': {platform: {'receipt': receipt}}}
        return verified_hashes(name, platform, {'version': 'test'}, report, files, files.__getitem__)

    def test_system_import_library_is_not_a_package_file(self):
        self.assertEqual(set(self.verify()), {'native/bridge', 'test/run.xl', 'xlang.package.json'})

    def test_user32_is_only_a_link_for_windows_sciter(self):
        for changed in (dict(name='pdf'), dict(platform='linux_x64'), dict(link='native/user32'),
                        dict(link='user32.dll'), dict(link='unverified'), dict(load=True), dict(source=True)):
            with self.subTest(changed=changed), self.assertRaisesRegex(ValueError, 'Unverified package code'):
                self.verify(**changed)


if __name__ == '__main__':
    unittest.main()
