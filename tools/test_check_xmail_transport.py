"""Checks for private XRT dependencies used by the XMail transport."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import check_xmail_transport as transport
import gen_xrt_symbol_table as table


class TransportLinkTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.header = (transport.ROOT / "src/common/xl6_xrt.h").read_text(encoding="utf8")
        cls.core = (transport.ROOT / "lib/xrt/xrt.h").read_text(encoding="utf8")
        cls.stub = "XRT_API void xrtExample(void);\n" + table.IMPLEMENTATION_MARKERS[1] + "\n"

    def render(self, declarations):
        with TemporaryDirectory() as temp:
            file = Path(temp) / "xrt.h"
            file.write_text(self.stub + declarations, encoding="utf8")
            return table._render(file)

    def test_registered_deadlines_match_core(self):
        declarations = transport.declarations(self.core, self.header)
        symbols = self.render(self.header)
        for name in transport.DEADLINES:
            self.assertEqual(declarations.count(name + "("), 1)
            self.assertEqual(symbols.count("XL_XRT_SYMBOL(" + name + ")"), 1)

    def test_changed_host_abi(self):
        with self.assertRaisesRegex(ValueError, "__xrtNetStreamRecv"):
            transport.declarations(self.core, self.header.replace("size_t iMaxBytes", "uint32 iMaxBytes"))

    def test_relative_timeout_fails_even_if_both_headers_change(self):
        bad = self.header.replace("double iDeadline", "int64 iTimeout")
        with self.assertRaisesRegex(ValueError, "__xrtNetConnect"):
            transport.declarations(bad, bad)

    def test_generator_rejects_missing_or_duplicate_private_link(self):
        for name in transport.DEADLINES:
            start = self.header.rindex("XRT_API ", 0, self.header.index(name))
            only = self.header[start:self.header.index(";", start) + 1]
            for changed in (self.header.replace(name, name + "Renamed"), self.header + "\n" + only):
                with self.subTest(name=name), self.assertRaisesRegex(ValueError, name):
                    self.render(changed)

    def test_generator_checks_each_native_signature(self):
        for before, after, symbol in (
            ("uint16 iPort", "uint32 iPort", "__xrtNetConnect"),
            ("size_t iMaxBytes", "uint32 iMaxBytes", "__xrtNetStreamRecv"),
            ("xnetstreamwait Wait", "int Wait", "__xrtNetStreamWait"),
        ):
            with self.subTest(symbol=symbol), self.assertRaisesRegex(ValueError, symbol):
                self.render(self.header.replace(before, after))


if __name__ == "__main__":
    unittest.main()
