"""Check offline eligibility and standalone files without loading a GUI or service."""

from hashlib import sha256
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

if __package__:
    from . import check_extlib_examples as examples
    from . import check_native_extlib as native
else:
    import check_extlib_examples as examples
    import check_native_extlib as native


class OfflineExamples(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.package = self.root / 'sciter'
        for folder in ('examples', 'native', 'resources'):
            (self.package / folder).mkdir(parents=True)
        (self.package / 'examples/packing_strip.xl').write_text('import sciter', encoding='utf-8')
        (self.package / 'native/bridge.dll').write_bytes(b'bridge')
        self.engine = self.package / 'resources/sciter-standard.engine'
        self.engine.write_bytes(b'engine')
        (self.package / 'examples/shelf_lights.xl').write_text('import sciter', encoding='utf-8')
        self.selected = {'sciter/packing_strip', 'sciter/shelf_lights'}

    def test_skip_older_trees_and_unverified_backend(self):
        with patch.object(examples, 'os', SimpleNamespace(name='posix')):
            self.assertFalse(examples.offline_names(self.root))
        with patch.object(examples, 'os', SimpleNamespace(name='nt')):
            self.assertEqual(examples.offline_names(self.root), self.selected)
            (self.package / 'examples/shelf_lights.xl').unlink()
            self.assertEqual(examples.offline_names(self.root), {'sciter/packing_strip'})
            (self.package / 'examples/packing_strip.xl').unlink()
            self.assertFalse(examples.offline_names(self.root))

    def test_jieba_supplier_feed_has_its_own_dictionary(self):
        package = self.root / 'jieba'
        for folder in ('examples', 'native', 'resources'):
            (package / folder).mkdir(parents=True)
        source = package / 'examples/term_intake.xl'
        source.write_text('dictionary + "/../examples/logistics.utf8"', encoding='utf-8')
        dictionary = package / 'examples/logistics.utf8'
        dictionary.write_bytes(b'Supplier 12 n')
        selected = {'jieba/term_intake'}
        inputs = examples.runtime_inputs(self.root, selected)
        self.assertEqual(inputs, {'jieba/examples/logistics.utf8': sha256(dictionary.read_bytes()).hexdigest()})
        seen = []

        def check(command, environment, cwd, expected, timeout, **kwargs):
            resources = Path(environment['XLANG_JIEBA_DICT'])
            location = resources.parent / 'examples' / dictionary.name
            if 'run' in command:
                self.assertEqual(location, dictionary)
                seen.append('jit')
            else:
                self.assertEqual(location, cwd / 'examples' / dictionary.name)
                self.assertNotIn('XLANG_PACKAGE_PATH', environment)
                seen.append('aot')
            self.assertEqual(location.read_bytes(), dictionary.read_bytes())
            return expected

        with patch.object(native, 'check_output', check), patch.object(native, 'run'):
            examples.run_offline(self.root / 'xl.exe', self.root, 10, selected)
        self.assertEqual(seen, ['jit', 'aot'])

    def test_isolated_engine_copy_and_recorded_input(self):
        fake = SimpleNamespace(name='nt', environ={'XLANG_SCITER_ENGINES': 'wrong', 'XLANG_PACKAGE_PATH': 'wrong'})
        seen = []

        def check(command, environment, cwd, expected, timeout, **kwargs):
            location = Path(environment['XLANG_SCITER_ENGINES'])
            self.assertEqual((location / self.engine.name).read_bytes(), b'engine')
            if 'run' in command:
                self.assertEqual(location, self.engine.parent)
                self.assertEqual(environment['XLANG_PACKAGE_PATH'], str(self.root))
                seen.append('jit')
            else:
                self.assertEqual(location, cwd / 'resources')
                self.assertNotIn('XLANG_PACKAGE_PATH', environment)
                self.assertEqual((cwd / 'bridge.dll').read_bytes(), b'bridge')
                seen.append('aot')
            return expected

        with patch.object(examples, 'os', fake), patch.object(native, 'check_output', check), patch.object(native, 'run'):
            digests = examples.runtime_inputs(self.root, self.selected)
            self.assertEqual(digests['sciter/resources/' + self.engine.name], sha256(b'engine').hexdigest())
            results = examples.run_offline(self.root / 'xl.exe', self.root, 10, self.selected)
        self.assertEqual(seen, ['jit', 'aot'] * 2)
        self.assertEqual(results['sciter/examples/shelf_lights.xl']['stdout'], 'Shelf B restocked: 32 green pixels')
        self.assertEqual(results['sciter/examples/packing_strip.xl']['stdout'], 'Packed 120 / 160 pixels')


if __name__ == '__main__':
    unittest.main()
