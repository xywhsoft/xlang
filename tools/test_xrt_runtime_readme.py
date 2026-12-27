"""Offline documentation checks for the installed XRT extension packages."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import xrt_runtime_readme as docs


class RuntimeReadmeTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.runtime = Path(temp.name) / "sdk"
        self.package = self.runtime / "extlibs/xmqtt"
        self.readme = self.package / "README.md"
        self.guide = self.runtime / "examples/packages/xmqtt.md"
        self.first = self.package / "examples" / (docs.CASES["xmqtt"][0] + ".xl")
        for path in [self.guide, self.first]:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.touch()

    def render(self, body, native=False):
        self.readme.write_text("# xmqtt\n\n" + body, encoding="utf8")
        return docs.render(self.runtime, "xmqtt", native)

    def test_check_staged_and_installed_readmes_against_original(self):
        original = self.runtime.parent / "source/xmqtt"
        original.mkdir(parents=True)
        source = original / "README.md"
        source.write_bytes(b"# xmqtt\r\n\r\n[tests](test/local.xl)\r\n")
        self.readme.write_bytes(source.read_bytes())
        docs.check_readme(self.package, original, native=True)
        docs.install_readmes(self.runtime, {"xmqtt": {"sha256": docs.digest(self.package), "native": True}})
        rendered = self.readme.read_bytes()
        self.assertNotEqual(rendered, source.read_bytes())
        docs.check_readme(self.package, original, native=True)
        self.assertEqual(self.readme.read_bytes(), rendered)
        for value in [rendered + b"extra", rendered.replace(b"[", b"!", 1),
                      rendered.replace(b"test/local.xl", b"test/other.xl")]:
            self.readme.write_bytes(value)
            with self.assertRaisesRegex(ValueError, "stale xmqtt lessons"):
                docs.check_readme(self.package, original, native=True)
        self.readme.write_bytes(rendered)
        self.guide.unlink()
        with self.assertRaisesRegex(ValueError, "missing SDK path"):
            docs.check_readme(self.package, original, native=True)

    def test_repeated_assembly_preserves_one_guide_and_checks_original(self):
        original = self.runtime.parent / "bindings/xmqtt"
        original.mkdir(parents=True)
        body = b"# xmqtt\n\n[tests](test/local.xl)\n"
        (original / "README.md").write_bytes(body)
        self.readme.write_bytes(body)
        products = {"xmqtt": {"sha256": docs.digest(self.package), "native": True}}
        with patch.object(docs, "BINDINGS", original.parent):
            docs.install_readmes(self.runtime, products)
            installed = self.readme.read_bytes()
            digest = products["xmqtt"]["sha256"]
            docs.install_readmes(self.runtime, products)
            self.assertEqual(self.readme.read_bytes(), installed)
            self.assertEqual(products["xmqtt"]["sha256"], digest)
            docs.check_readme(self.package, original, native=True)
            (original / "README.md").write_bytes(body + b"changed\n")
            with self.assertRaisesRegex(ValueError, "stale xmqtt lessons"):
                docs.install_readmes(self.runtime, products)
            self.assertEqual(self.readme.read_bytes(), installed)

    def test_offline_guide_and_development_references(self):
        self.readme.write_text("# xmqtt\n\n[test](test/local.xl) [duplicate](test/local.xl) [bench](bench/local.c)\n"
                    "[peer](../xhttp/test/unit.xl) [details](../../../docs/README.md)\n"
                    "[vendor](vendor/LICENSE) [site](https://example.com/)\n", encoding="utf8")
        license_file = self.package / "vendor/LICENSE"
        license_file.parent.mkdir()
        license_file.write_bytes(b"vendor\r\n")
        products = {"xmqtt": {"sha256": docs.digest(self.package)}}
        docs.install_readmes(self.runtime, products)
        result = self.readme.read_text(encoding="utf8")
        self.assertEqual(products["xmqtt"]["sha256"], docs.digest(self.package))
        self.assertEqual(license_file.read_bytes(), b"vendor\r\n")
        self.assertIn(f"./xl run extlibs/xmqtt/examples/{self.first.name}", result)
        self.assertIn("(../../examples/packages/xmqtt.md)", result)
        self.assertEqual(result.count("lib/bindings/xmqtt/test/local.xl"), 1)
        self.assertIn("lib/bindings/xhttp/test/unit.xl", result)
        self.assertIn("`docs/README.md`", result)
        self.assertIn("[vendor](vendor/LICENSE) [site](https://example.com/)", result)

    def test_unshipped_commands_only_removed_from_source_mqtt(self):
        bindings = self.runtime.parent / "bindings"
        example = bindings / "xmqtt/hosted/examples/online.xl"
        example.parent.mkdir(parents=True)
        example.touch()
        body = ("[TCP](hosted/examples/online.xl)\n```powershell\n"
                "./xl.exe run extlibs/xmqtt/examples/online.xl --native-linkage dynamic\n```\n")
        with patch.object(docs, "BINDINGS", bindings):
            result = self.render(body)
            self.assertIn("原生包", result)
            self.assertIn("lib/bindings/xmqtt/hosted/examples/online.xl", result)
            self.assertNotIn("--native-linkage", result)
            example.unlink()
            with self.assertRaises(ValueError):
                self.render(body)
        native = body.replace("](hosted/", "](")
        with self.assertRaisesRegex(ValueError, "missing SDK path"):
            self.render(native, True)
        (self.package / "examples/online.xl").touch()
        self.assertIn(native, self.render(native, True))
        self.assertEqual(self.render(body, True), self.render(native, True))
        self.assertIn("[TCP](examples/online.xl#demo)",
                      self.render("[TCP](hosted/examples/online.xl#demo)", True))

    def test_rebuilt_chapter_has_its_own_anchor_set(self):
        chapter = self.runtime / "examples/learn/extlibs/http/README.md"
        chapter.parent.mkdir(parents=True)
        chapter.touch()
        result = self.render("[lesson](../../../examples/learn/extlibs/http/README.md#old)")
        self.assertIn("[lesson](../../examples/learn/extlibs/http/README.md)", result)
        self.assertNotIn("#old", result)

    def test_explanatory_code_is_unchanged(self):
        code = "`[literal](absent)`\n```xl\n[text](absent)\n```\n~~~\n[demo](absent)\n~~~\n"
        self.assertIn(code, self.render(code))

    def test_missing_targets_traversal_and_case_drift(self):
        for target in ["examples/absent.xl", "examples/" + self.first.name.upper(),
                       "../../../escape", "%2Ftmp", "D:/sdk", "missing/license"]:
            with self.subTest(target=target), self.assertRaises(ValueError):
                self.render(f"[link]({target})")
        with self.assertRaisesRegex(ValueError, "missing SDK path"):
            self.render("`./xl run extlibs/xmqtt/examples/no.xl`")
        self.guide.unlink()
        with self.assertRaisesRegex(ValueError, "missing SDK path"):
            self.render("example")

    def test_no_rehash_after_unexpected_change(self):
        self.render("original")
        info = {"xmqtt": {"sha256": docs.digest(self.package)}}
        self.first.write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "package changed"):
            docs.install_readmes(self.runtime, info)
        self.assertEqual(self.readme.read_text(encoding="utf8"), "# xmqtt\n\noriginal")


if __name__ == "__main__":
    unittest.main()
