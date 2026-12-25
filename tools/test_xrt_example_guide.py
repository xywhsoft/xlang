"""Keep the source kit's offline examples and lesson navigation self-contained."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xrt_examples as runner
import stage_xrt_distribution as kit
from eco_packages import digest as tree_hash
import xrt_example_guide as guide


class GuideTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name).resolve() / "kit/runtime"
        self.extlibs = root / "extlibs"
        self.examples = root / "examples"
        (self.examples / "learn").mkdir(parents=True)
        lessons = [dict(title="Learn", path="extlibs/xb/lesson.xl", extension=dict(name="xb"))]
        (self.examples / "learn/catalog.json").write_text(json.dumps(dict(lessons=lessons)))
        self.products = {}
        for name in ("xa", "xb"):
            package = self.extlibs / name
            (package / "examples").mkdir(parents=True)
            deps = [dict(name="xa")] if name == "xb" else []
            (package / "xlang.package.json").write_text(json.dumps(dict(dependencies=deps)))
            (package / "examples/run.xl").write_text("println(1)")
            self.products[name] = dict(examples=2 if name == "xa" else 1)
        self.helper = "xa/examples/part.xl"
        (self.extlibs / self.helper).write_text("export func value() as int\n    return 1\nend\n")
        self.source = self.extlibs / "xb/examples/run.xl"
        self.source.write_text('from "../../xa/examples/part.xl" import value\nprintln(value())\n')
        overrides = patch.multiple(guide, SUPPORT={self.helper}, FIRST=dict(xa="First", xb="Next"),
                                   exercises=lambda name, first: (),
                                   CASES=dict.fromkeys(self.products, ("run", "1")))
        overrides.start()
        self.addCleanup(overrides.stop)

    def test_practice_commands_and_expected_output(self):
        for stem in ("next", "last"):
            (self.extlibs / f"xa/examples/{stem}.xl").write_text("println(1)")
        self.products["xa"]["examples"] += 2
        rows = (("next", "Read a value.", "1"), ("last", "Read two values.", "1\n2"))
        with patch.object(guide, "exercises", side_effect=lambda name, _: rows if name == "xa" else ()):
            guide.write_guides(self.examples, self.products)
        text = (self.examples / "packages/xa.md").read_text(encoding="utf8")
        self.assertEqual(text.count("./xl run extlibs/xa/examples/"), 3)
        for stem, description, output in rows:
            self.assertIn(f"./xl run extlibs/xa/examples/{stem}.xl", text)
            self.assertIn(description, text)
            self.assertIn("```text\n" + output + "\n```", text)

    def test_practice_program_must_be_available_and_runnable(self):
        for stem in ("part", "absent"):
            with self.subTest(stem=stem), patch.object(guide, "exercises", return_value=((stem, "Read", "1"),)):
                with self.assertRaisesRegex(ValueError, "missing practice program"):
                    guide.write_guides(self.examples, self.products)
            (self.examples / "packages").rmdir()

    def test_top_level_program_with_a_shared_helper(self):
        counts = kit.write_guide(self.examples, self.products, [])
        self.assertEqual(counts, {"xa": dict(programs=1, support=1), "xb": dict(programs=1, support=0)})
        index = (self.examples / "README.md").read_text(encoding="utf8")
        self.assertIn("共 2 个范例入口和 1 个", index)
        self.assertIn("| [xa](packages/xa.md) | 1 | 1 | [2]", index)
        text = (self.examples / "packages/xb.md").read_text(encoding="utf8")
        self.assertIn("./xl run extlibs/xb/examples/run.xl", text)
        self.assertIn("[Learn](../learn/extlibs/xb/lesson.xl)", text)
        self.assertIn("[xa](xa.md)", text)
        self.assertIn("../../extlibs/xa/examples/part.xl", text)
        other = (self.examples / "packages/xa.md").read_text(encoding="utf8")
        self.assertEqual(other.count("part.xl"), 2)
        self.assertNotIn("./xl run extlibs/xa/examples/part.xl", other)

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
            counts = guide.write_guides(self.examples, self.products)
        self.assertEqual(counts["xmqtt"], dict(programs=2, support=2))
        text = (self.examples / "packages/xmqtt.md").read_text(encoding="utf8")
        self.assertIn("linux_x64", text)
        self.assertIn("./xl run extlibs/" + guide.MQTT_FORWARD, text)
        for key in guide.MQTT_SUPPORT:
            self.assertEqual(text.count("../../extlibs/" + key), 2)

    def test_imported_program_remains_an_entry(self):
        entry = self.extlibs / "xa/examples/run.xl"
        entry.write_text("export func value() as int\n    return 1\nend\nprintln(value())\n")
        self.source.write_text(self.source.read_text() + 'import "../../xa/examples/run.xl" as program\n')
        counts = guide.write_guides(self.examples, self.products)
        self.assertEqual(counts["xa"], dict(programs=1, support=1))

    def test_helper_can_import_another_helper(self):
        second = "xa/examples/second.xl"
        (self.extlibs / second).write_text("export func value() as int\n    return 1\nend\n")
        (self.extlibs / self.helper).write_text('import "./second.xl" as inner\n')
        self.products["xa"]["examples"] += 1
        with patch.object(guide, "SUPPORT", {self.helper, second}):
            counts = guide.write_guides(self.examples, self.products)
            self.assertEqual(counts["xa"], dict(programs=1, support=2))

    def test_unreachable_support_cycle_rejected(self):
        second = "xa/examples/second.xl"
        (self.extlibs / second).write_text('import "./part.xl" as part\n')
        (self.extlibs / self.helper).write_text('import "./second.xl" as inner\n')
        self.products["xa"]["examples"] += 1
        self.source.write_text("println(1)")
        with patch.object(guide, "SUPPORT", {self.helper, second}):
            with self.assertRaisesRegex(ValueError, "unreachable"):
                guide.write_guides(self.examples, self.products)

    def test_checker_roles_and_stale_report(self):
        src = self.extlibs.parent
        root = src.parent
        counts = kit.write_guide(self.examples, self.products, [])
        packages = {name: dict(row, sha256=tree_hash(self.extlibs / name))
                    for name, row in self.products.items()}
        report = dict(revision="1", packages=packages, exampleCounts=counts, runtimeSha256=tree_hash(src))
        kit.save(root / "report.json", report)
        inputs = dict(revision="1", products=self.products)
        with patch.object(runner, "BINDINGS", self.extlibs), patch.object(runner, "audit", return_value=inputs), \
                patch.object(runner, "stage_toolchain", return_value={}), patch.object(runner.subprocess, "run") as run:
            run.return_value.returncode = 0
            run.return_value.stdout = b"ok"
            output = root.parent / "checks"
            self.assertTrue(runner.check(root / "xl", root, output, 1, kit=root))
            results = json.loads((output / "report.json").read_bytes())
            self.assertEqual(results["exampleCounts"], counts)
            self.assertEqual(results["examples"]["extlibs/" + self.helper]["role"], "support")
            self.assertEqual(results["examples"]["extlibs/xa/examples/run.xl"]["role"], "program")
            counts["xa"].update(programs=2, support=0)
            kit.save(root / "report.json", report)
            with self.assertRaisesRegex(ValueError, "program and support"):
                runner.check(root / "xl", root, root.parent / "stale", 1, kit=root)
            # One combined import probe, followed by the three source files.
            self.assertEqual(results["combinedImports"]["packages"], ["xa", "xb"])
            self.assertTrue(results["combinedImports"]["passed"])
            self.assertEqual(run.call_count, 4)

    def test_nested_imports_link_all_sources_once(self):
        root = "xb/examples/run.xl"
        nested = "xa/examples/run.xl"
        (self.extlibs / self.helper).write_text('import "./run.xl" as shared\n', encoding="utf-8-sig")
        self.source.write_text('from "../../xa/examples/part.xl" import value\n'
                               'import "../../xa/examples/part.xl" as part\n')
        guide.write_guides(self.examples, self.products)
        page = (self.examples / "packages/xb.md").read_text(encoding="utf8")
        self.assertEqual(page.count("../../extlibs/" + self.helper), 1)
        self.assertEqual(page.count("../../extlibs/" + nested), 1)
        edges = {root: [self.helper, self.helper], self.helper: [root, nested], nested: [nested]}
        self.assertEqual(guide.example_sources(root, edges), [root, self.helper, nested])
        self.assertEqual(guide.example_sources(root, {}), [root])

    def test_unresolved_relative_import(self):
        self.source.write_text('import "./unknown.xl" as other')
        with self.assertRaisesRegex(ValueError, "missing example"):
            guide.write_guides(self.examples, self.products)

    def test_missing_program_or_guide(self):
        with self.assertRaisesRegex(ValueError, "first program"):
            guide.write_guides(self.examples, {"xa": self.products["xa"]})
        with patch.dict(guide.CASES, xa=("absent", "")), self.assertRaisesRegex(ValueError, "first program"):
            guide.write_guides(self.examples, self.products)

    def test_changed_directory_rejected(self):
        (self.extlibs / "xa/examples/one_more.xl").write_text("println(2)")
        with self.assertRaisesRegex(ValueError, "count changed"):
            guide.write_guides(self.examples, self.products)

    def test_unused_support_declaration_rejected(self):
        self.source.write_text("println(1)")
        with self.assertRaisesRegex(ValueError, "support file"):
            guide.write_guides(self.examples, self.products)


if __name__ == "__main__":
    unittest.main()
