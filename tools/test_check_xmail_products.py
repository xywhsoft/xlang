"""Mail declaration and staged-package checks without a compiler or upstream checkout."""

import shutil
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xmail_products as mail
from check_xmail_content import check_installed
from inventory_xrt_extlibs import inventory


class MailSurfaceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        raw = (mail.PACKAGE / "vendor/xmail.h").read_text(encoding="utf8")
        cls.table = inventory(raw.split("#if defined(XMAIL_IMPLEMENTATION) && !defined(XMAIL_IMPLEMENTATION_ONCE)")[0])

    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.package = Path(temporary.name) / "xmail"
        shutil.copytree(mail.PACKAGE, self.package)

    def mutate(self, file, before, after):
        path = self.package / file
        source = path.read_text(encoding="utf8")
        self.assertIn(before, source)
        path.write_text(source.replace(before, after, 1), encoding="utf8")

    def test_coverage_counts_upstream_names_once(self):
        mapping, constants, fields = mail.language_mapping(self.table)
        self.assertEqual((len(self.table["functions"]), len(mapping), len(constants)), (89, 43, 40))
        self.assertEqual((len(fields), sum(map(len, fields.values()))), (5, 39))
        self.assertEqual(fields["MessageView"]["headerCount"], "HeaderCount")
        self.assertEqual(set(mapping["xrtMailAddressValid"]["members"]), {"addressValid", "addressParts"})
        for kind in ("Header", "Multipart"):
            actual = set(mapping["xrtMail" + kind + "CursorInit"]["members"])
            self.assertEqual(actual, {kind + "Cursor.open", "MessageView." + kind.lower() + "Cursor"})
        self.assertFalse(mapping.keys() & mail.NETWORK)

    def test_wrong_call_in_shared_initializer(self):
        self.mutate("native/message.c", "xrtMailHeaderCursorInit(", "xrtMailParamCursorInit(")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "wrong native function"):
            mail.language_mapping(self.table)

    def test_duplicate_getter(self):
        self.mutate("src/message.xl", "func headers()", "func source()")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "duplicate getter"):
            mail.language_mapping(self.table)

    def test_unknown_constant(self):
        self.mutate("src/fields.xl", "XMAIL_NEXT_ERROR", "XMAIL_NEXT_BAD")
        with patch.object(mail, "PACKAGE", self.package), self.assertRaisesRegex(ValueError, "mail constant"):
            mail.language_mapping(self.table)

    def test_stale_view_code_rejected(self):
        check_installed(self.package)
        self.mutate("native/message.c", "xrtValueRetain(source)", "source")
        with self.assertRaisesRegex(ValueError, "native/message.c"):
            check_installed(self.package)

    def test_stale_module_dependencies_rejected(self):
        self.mutate("xlang.package.json", '"XRT_MODULE_VALUE",', "")
        with self.assertRaisesRegex(ValueError, "current XRT modules"):
            check_installed(self.package)


if __name__ == "__main__":
    unittest.main()
