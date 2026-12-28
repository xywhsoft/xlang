"""Regression checks for the two Sciter SDK inventories."""
import tempfile
from pathlib import Path
import unittest

from tools.check_sciter_api import (check_bridge, compiled_members, control_ids, declarations, measurements,
                                    source_identifiers, verify_controls)


class SciterInventoryTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.file = self.root / 'input'

    def test_gimple_reads_are_specific_to_compiled_adapters(self):
        lines = [
            r'  [lib\sciter_dom.inc:99:12] _1 = api->SciterGetExpando;',
            '  [/src/sciter_window.inc:14:12] _2 = api->SciterGetExpando;',
            ' {anonymous}::dom_do<&_ISciterAPI::SciterDo> (void * handle)',
            '  [/sdk/sciter-x-api.h:12:22] _3 = api->HeaderOnly;',
            '  [/sdk/other.inc:99:12] _4 = api->NotAnAdapter;',
            '  [/src/sciter_graphics.inc:14:9] _5 = api->imageCreate;',
            '  [/src/sciter_dom.inc:17:18] _6 = api->SciterGetExpandoExtra;',
        ]
        tables = {'api': ['SciterGetExpando', 'SciterDo', 'HeaderOnly', 'NotAnAdapter'],
                  'graphics': ['imageCreate', 'SciterDo']}
        result = compiled_members(lines, tables)
        self.assertEqual(result['api']['memberRead'], ['SciterGetExpando'])
        self.assertEqual(result['api']['templateArgument'], ['SciterDo'])
        self.assertEqual(result['api']['noReference'], ['HeaderOnly', 'NotAnAdapter'])
        self.assertEqual(result['graphics']['noReference'], ['SciterDo'])
        with self.assertRaisesRegex(ValueError, 'graphics'):
            compiled_members(lines[:2], tables)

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
