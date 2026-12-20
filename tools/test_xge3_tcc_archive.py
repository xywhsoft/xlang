"""Small COFF and ar fixtures for the Windows static XGE package."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from xge3_tcc_archive import members, section_count


def member(name, body):
    header = name.ljust(16) + b" " * 32 + str(len(body)).encode().ljust(10) + b"`\n"
    return header + body + (b"\n" if len(body) % 2 else b"")


class ArchiveTests(unittest.TestCase):
    def read_archive(self, data):
        with TemporaryDirectory() as temp:
            path = Path(temp) / "libengine.a"
            path.write_bytes(data)
            return list(members(path))

    def test_import_tables_padding_order_and_long_names(self):
        first = b"very_long_member_name.o/\n"
        table = first + b"xge_ime_win32_tsf.c.o/\n"
        data = (b"!<arch>\n" + member(b"/", b"index") + member(b"//", table)
                + member(b"short.o/", b"odd") + member(b"/" + str(len(first)).encode(), b"body")
                + member(b"/0", b"last"))
        self.assertEqual(self.read_archive(data), [
            ("short.o", b"odd"), ("xge_ime_win32_tsf.c.o", b"body"),
            ("very_long_member_name.o", b"last")])

    def test_reject_incomplete_or_external_members(self):
        for data in (b"!<thin>\n", b"!<arch>\npartial", b"!<arch>\n" + member(b"x/", b"data")[:-1],
                     b"!<arch>\n" + member(b"/0", b"data")):
            with self.subTest(data=data), self.assertRaises(ValueError):
                self.read_archive(data)

    def test_distinguish_amd64_coff_bigobj_and_import_stubs(self):
        self.assertEqual(section_count(b"\x64\x86\x02\x01" + bytes(16)), 258)
        obj = bytearray(56)
        obj[:8] = bytes.fromhex("0000ffff02006486")
        obj[12:28] = bytes.fromhex("c7a1bad1eebaa94baf20faf66aa4dcb8")
        obj[44:48] = (65537).to_bytes(4, "little")
        self.assertEqual(section_count(obj), 65537)
        obj[12:28] = bytes(16)
        for other in (obj, b"\x4C\x01" + bytes(18), b""):
            with self.assertRaises(ValueError):
                section_count(other)


if __name__ == "__main__":
    unittest.main()
