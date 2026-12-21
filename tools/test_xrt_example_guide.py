"""Keep the source kit's offline examples and lesson navigation self-contained."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import xrt_example_guide as guide


class GuideTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name).resolve()
        self.extlibs = root / "extlibs"
        self.examples = root / "examples"
        (self.examples / "learn").mkdir(parents=True)
        lessons = [dict(title="Learn", path="extlibs/b/lesson.xl", extension=dict(name="b"))]
        (self.examples / "learn/catalog.json").write_text(json.dumps(dict(lessons=lessons)))
        self.products = {}
        for name in ("a", "b"):
            package = self.extlibs / name
            (package / "examples").mkdir(parents=True)
            deps = [dict(name="a")] if name == "b" else []
            (package / "xlang.package.json").write_text(json.dumps(dict(dependencies=deps)))
            (package / "examples/run.xl").write_text("println(1)")
            self.products[name] = dict(examples=2 if name == "a" else 1)
        self.helper = "a/examples/part.xl"
        (self.extlibs / self.helper).write_text("export func value() as int\n    return 1\nend\n")
        self.source = self.extlibs / "b/examples/run.xl"
        self.source.write_text('from "../../a/examples/part.xl" import value\nprintln(value())\n')
        overrides = patch.multiple(guide, SUPPORT={self.helper}, FIRST=dict(a="First", b="Next"),
                                   CASES=dict.fromkeys(self.products, ("run", "1")))
        overrides.start()
        self.addCleanup(overrides.stop)

    def test_top_level_program_with_a_shared_helper(self):
        guide.write_guides(self.examples, self.products)
        text = (self.examples / "packages/b.md").read_text(encoding="utf8")
        self.assertIn("./xl run extlibs/b/examples/run.xl", text)
        self.assertIn("[Learn](../learn/extlibs/b/lesson.xl)", text)
        self.assertIn("[a](a.md)", text)
        self.assertIn("../../extlibs/a/examples/part.xl", text)
        other = (self.examples / "packages/a.md").read_text(encoding="utf8")
        self.assertEqual(other.count("part.xl"), 2)
        self.assertNotIn("./xl run extlibs/a/examples/part.xl", other)

    def test_native_mqtt_guide(self):
        folder = self.extlibs / "xmqtt"
        (folder / "examples").mkdir(parents=True)
        (folder / "xlang.package.json").write_text('{"dependencies":[]}')
        (folder / "examples/first.xl").write_text("println(1)")
        (self.extlibs / guide.MQTT_FORWARD).write_text(
            'import "./ws_loopback_peer.xl" as ws\nimport "./tls_lesson_identity.xl" as tls')
        for key in guide.MQTT_SUPPORT:
            (self.extlibs / key).write_text("export class Helper")
        self.products["xmqtt"] = dict(examples=4, native=dict(platform="linux_x64"))
        with patch.dict(guide.FIRST, xmqtt="MQTT"), patch.dict(guide.CASES, xmqtt=("first", "1")):
            guide.write_guides(self.examples, self.products)
        text = (self.examples / "packages/xmqtt.md").read_text(encoding="utf8")
        self.assertIn("linux_x64", text)
        self.assertIn("./xl run extlibs/" + guide.MQTT_FORWARD, text)
        for key in guide.MQTT_SUPPORT:
            self.assertEqual(text.count("../../extlibs/" + key), 2)

    def test_unresolved_relative_import(self):
        self.source.write_text('import "./unknown.xl" as other')
        with self.assertRaisesRegex(ValueError, "missing example"):
            guide.write_guides(self.examples, self.products)

    def test_missing_program_or_guide(self):
        with self.assertRaisesRegex(ValueError, "first program"):
            guide.write_guides(self.examples, {"a": self.products["a"]})
        with patch.dict(guide.CASES, a=("absent", "")), self.assertRaisesRegex(ValueError, "first program"):
            guide.write_guides(self.examples, self.products)

    def test_changed_directory_rejected(self):
        (self.extlibs / "a/examples/one_more.xl").write_text("println(2)")
        with self.assertRaisesRegex(ValueError, "count changed"):
            guide.write_guides(self.examples, self.products)

    def test_unused_support_declaration_rejected(self):
        self.source.write_text("println(1)")
        with self.assertRaisesRegex(ValueError, "support file"):
            guide.write_guides(self.examples, self.products)


if __name__ == "__main__":
    unittest.main()
