"""Exercise XSSH ABI and language checks without an installed package."""

from copy import deepcopy
import json
from pathlib import Path
import re
import shutil
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xssh as ssh
from inventory_xrt_extlibs import inventory
import stage_xrt_source_package as staging


class WireMapping(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.root = Path(temp.name)
        cls.package = cls.root / "lib/bindings/xssh"
        shutil.copytree(ssh.PACKAGE, cls.package)
        header = (cls.package / "vendor/xssh.h").read_text(encoding="utf8")
        cls.table = inventory(header.split("#if defined(XSSH_IMPLEMENTATION) && !defined(XSSH_IMPLEMENTATION_ONCE)")[0])
        cls.manifest = json.loads((cls.package / "xlang.package.json").read_bytes())

    def audit(self, manifest=None):
        with patch.object(ssh, "PACKAGE", self.package):
            return ssh.language_mapping(self.table, manifest or self.manifest)

    def reject(self, name, old, new):
        file = self.package / name
        original = file.read_bytes()
        text = original.decode("utf8").replace("\r\n", "\n")
        self.assertIn(old, text)
        try:
            file.write_text(text.replace(old, new, 1), encoding="utf8")
            with self.assertRaises(ValueError):
                self.audit()
        finally:
            file.write_bytes(original)

    def test_inventory(self):
        mapping, constants = self.audit()
        self.assertEqual(set(mapping), set(ssh.wire(self.table["functions"])))
        self.assertEqual(len(mapping), 31)
        self.assertEqual(sum(len(row["overloads"]) for row in mapping.values()), 42)
        self.assertEqual(sum(row["direct"] for row in mapping.values()), 5)
        self.assertEqual(len(constants), 12)
        self.assertEqual(constants["XSSH_NEED_MORE"], 1)

    def test_duplicate_macro(self):
        # The inventory of the implementation header has a different outer
        # guard. Build both independent declaration-header witnesses.
        key = "XSSH_MSG_USERAUTH_SUCCESS"
        rows = deepcopy(self.table["macros"][key])
        self.assertEqual(len(rows), 2)
        for row in rows:
            row["guards"] = ("ifndef XSSH_DECLARATIONS_H", *row["guards"][1:])
        data = {"macros": {key: rows}}
        self.assertEqual(len(ssh.probe_table(data)["macros"][key]), 1)
        self.assertEqual(len(data["macros"][key]), 2)
        for index in (0, 1):
            for field in ("guards", "declaration"):
                broken = deepcopy(data)
                broken["macros"][key][index][field] = ()
                with self.assertRaises(ValueError):
                    ssh.probe_table(broken)

    def test_constants(self):
        for line in (self.package / "src/wire.xl").read_text().splitlines():
            if line.startswith("export const"):
                with self.subTest(constant=line):
                    self.reject("src/wire.xl", line, line + "0" if not line.endswith(" 0") else line + "1")

    def test_physical_order(self):
        for old, new in (("preferred, available", "available, preferred"),
                         ("&w, count, inputs, inputCount", "&w, inputCount, inputs, count"),
                         ("r.Position - view.Size", "r.Position"),
                         ("data, length}, position", "data, position}, length"),
                         ("*next = w.Size", "*next = size"),
                         ("*next = r.Position", "*next = position"),
                         ("&view, negative", "&view, NULL"),
                         ("match.Data - preferred.Data", "match.Data - available.Data"),
                         ("size_t Offset, Size", "size_t Size, Offset")):
            with self.subTest(field=old):
                self.reject("include/xlang_xssh_wire.h", old, new)

    def test_output_types(self):
        self.reject("src/wire.xl", "c_size Offset", "c_int Offset")
        self.reject("src/wire.xl", "c_size Size", "uint64 Size")
        self.reject("src/wire.xl", "array<bytes>", "array<string>")
        self.reject("src/wire.xl", "@c_outputs(-1,3,4,5)", "@c_outputs(-1,3,5,4)")
        self.reject("src/wire.xl", "position=0", "position=1")
        self.reject("src/wire.xl", "WireWriter", "Writer")

    def test_package(self):
        for key in self.manifest["artifact"]:
            changed = deepcopy(self.manifest)
            del changed["artifact"][key]
            with self.assertRaises(ValueError):
                self.audit(changed)
        with patch.object(staging, "ROOT", self.root):
            target = staging.stage("xssh", self.root / "stage")
            with patch.object(ssh, "PACKAGE", self.package):
                ssh.check_installed(target)
                for entry in ("vendor/LICENSE", "vendor/xssh.h", "include/xlang_xssh_wire.h",
                              "src/wire.xl", "examples/wire_roundtrip.xl", "README.md"):
                    file = target / entry
                    data = file.read_bytes()
                    file.write_bytes(data + b"\n")
                    with self.assertRaises(ValueError):
                        ssh.check_installed(target)
                    file.write_bytes(data)


def wrong_symbol(name):
    def test(self):
        self.reject("include/xlang_xssh_wire.h", name + "(", "other(")
    return test


for index, (_, suffix, _, _) in enumerate(ssh.expected_api()):
    def missing_overload(self, at=index):
        line = [row for row in (self.package / "src/wire.xl").read_text().splitlines()
                if "static extern" in row][at]
        self.reject("src/wire.xl", line, "")
    setattr(WireMapping, f"test_overload_{index}", missing_overload)

for symbol in re.findall(r"\b(xrtSsh\w+)\(", (ssh.PACKAGE / "include/xlang_xssh_wire.h").read_text()):
    setattr(WireMapping, f"test_call_{symbol}", wrong_symbol(symbol))


if __name__ == "__main__":
    unittest.main()
