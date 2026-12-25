"""Regression checks for the two Sciter SDK inventories."""
import tempfile
from pathlib import Path
import unittest

from tools.check_sciter_api import (check_bridge, control_ids, declarations, measurements,
                                    source_identifiers, verify_controls)


class SciterInventoryTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.file = self.root / 'input'

    def test_specific_adapter(self):
        for engine in ('standard', 'legacy'):
            (self.root / f'sciter_{engine}.cpp').write_text(f'#include "{engine}.inc"')
            (self.root / f'{engine}.inc').write_text(engine)
        (self.root / 'common.inc').write_text('common // omitted')
        self.assertEqual(source_identifiers(self.root, 'legacy'), {'legacy', 'common'})
        self.assertEqual(source_identifiers(self.root, 'standard'), {'standard', 'common'})

    def test_conditional_declarations(self):
        self.file.write_text('/* SCFN(ignored) */ SCFN( Live )();\n'
                             '// SCFN(hidden)\n#if 0\nSCFN(Disabled)();\n#endif\n')
        self.assertEqual(declarations(self.file), ['Live', 'Disabled'])
        self.file.write_text('SCFN(one)(); SCFN(one)();')
        with self.assertRaises(ValueError):
            declarations(self.file)

    def test_signatures_and_completeness(self):
        tables = {'api': ['First', 'Second'], 'request': ['Request']}
        lines = 'legacy 9\napi First available\napi Second null\nrequest Request notDeclared\n'
        self.file.write_text(lines)
        self.assertEqual(measurements(self.file, 'legacy', tables)['api', 'Second'], 'null')
        for variant in (lines.replace('legacy 9', 'standard 10'), lines + 'api First null\n',
                        lines.replace('null', 'unmeasured'), lines.replace('api Second null\n', ''),
                        lines.replace('Second', 'Missing')):
            with self.subTest(variant=variant), self.assertRaises(ValueError):
                self.file.write_text(variant)
                measurements(self.file, 'legacy', tables)

    def test_control_ids(self):
        self.file.write_text('CTL_EDIT = 2,\nCTL_HTMLAREA = 12,\nCTL_LINK = CTL_EDIT,\n')
        classic = control_ids(self.file)
        ids = {'legacy': classic, 'standard': dict(classic, CTL_HTMLAREA=20)}
        (self.root / 'src').mkdir()
        path = self.root / 'src/dom.xl'
        path.write_text('export const c_uint CTL_EDIT = 2\nexport const c_uint CTL_LINK = 2\n'
                        'export const c_uint CLASSIC_CTL_HTMLAREA = 12\n'
                        'export const c_uint STANDARD_CTL_HTMLAREA = 20\n')
        self.assertEqual(verify_controls(ids, self.root), 4)
        path.write_text(path.read_text().replace('20', '12'))
        with self.assertRaises(ValueError):
            verify_controls(ids, self.root)

    def test_compatibility_wrapper(self):
        (self.root / 'include').mkdir()
        (self.root / 'src').mkdir()
        header = self.root / 'include/abi.h'
        header.write_text('void xl_sciter_run(void*);\nint xl_sciter_run_checked(void*);\n')
        (self.root / 'src/main.xl').write_text('extern "xl_sciter_run_checked" func run() as c_int\n')
        self.assertEqual(check_bridge(self.root, None)['xlangFunctions'], 1)
        header.write_text(header.read_text() + 'int xl_sciter_extra(void*);\n')
        with self.assertRaises(ValueError):
            check_bridge(self.root, None)


if __name__ == '__main__':
    unittest.main()
