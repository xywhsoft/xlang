"""Test source relocation and retirement diagnostics for the shared XRT consumer."""

import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch

from check_xrt_shared_consumer import (
    EXERCISE_OK, LOADER, dependency_names, exercise_module, sha256, shared_entry, stage_fixtures,
)


class MqttNativeHeaderTests(unittest.TestCase):
    def test_reject_source_overlays_before_compiling(self):
        from check_xrt_mqtt_kit import providers
        from check_xrt_shared_consumer import verify
        from stage_xmqtt_native import HOSTED, check_native_header, native_header

        key = "include/xlang_xmqtt.h"
        source = (HOSTED.parent / key).read_text(encoding="utf-8")
        expanded = native_header(source)
        worker = "#define XMQTT_MODULE_XMQTT_JOURNAL_WORKER\n"
        self.assertEqual(expanded.count(worker), 1)
        with TemporaryDirectory() as temp:
            sdk = Path(temp)
            package = sdk / "extlibs/xmqtt"
            path = package / key
            path.parent.mkdir(parents=True)
            path.write_text(expanded, encoding="utf-8", newline="\r\n")
            check_native_header(package)
            for data in (source, expanded.replace(worker, ""), expanded.replace(worker, worker * 2)):
                with self.subTest(size=len(data)):
                    path.write_text(data, encoding="utf-8")
                    with self.assertRaisesRegex(ValueError, "xmqtt native include"):
                        providers(package)
                    with self.assertRaisesRegex(ValueError, "xmqtt native include"):
                        verify(sdk / "xl", sdk / "out", "xmqtt", "compat_codec", "")
                    self.assertFalse((sdk / "out").exists())

    def test_reject_ambiguous_or_already_expanded_source(self):
        from stage_xmqtt_native import native_header

        marker = "#define XMQTT_MODULE_XMQTT_JOURNAL\n"
        for text in ("", marker * 2, native_header(marker)):
            with self.subTest(text=text), self.assertRaisesRegex(ValueError, "journal definition"):
                native_header(text)


class SharedLoaderTests(unittest.TestCase):
    output = b"passed\r\npassed\r\nshared consumer and selected providers physically unloaded\r\n"

    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.image = Path(temp.name) / "consumer.dll"
        self.provider = Path(temp.name) / "provider.dll"
        self.image.write_bytes(b"consumer")
        self.provider.write_bytes(b"provider")
        self.report = self.image.parent / "loader-failure.json"

    def failure(self, reason, **kwargs):
        with patch("check_xrt_shared_consumer.subprocess.run", **kwargs) as run:
            with self.assertRaisesRegex(RuntimeError, reason):
                exercise_module(self.image, [self.provider], {}, "passed")
            run.assert_called_once()
        result = json.loads(self.report.read_bytes())
        self.assertEqual(result["files"], {path.name: sha256(path) for path in (self.image, self.provider)})
        self.assertIn("xl_script_runtime_retire_checked", result["loader"])
        return result

    def test_success_requires_physical_unload(self):
        completed = subprocess.CompletedProcess([], 0, self.output, b"")
        with patch("check_xrt_shared_consumer.subprocess.run", return_value=completed) as run:
            output = exercise_module(self.image, [], {}, "passed")
            self.assertIn("faulthandler", run.call_args.args[0])
        self.assertEqual(output.splitlines(), self.output.decode().splitlines())
        self.assertFalse(self.report.exists())

    def test_zero_never_counts_as_a_successful_export(self):
        # Run the isolated loader against a stub handle. A failing call may
        # already have printed its expected output before raising an error.
        for step in (1, 2):
            with self.subTest(step=step):
                artifact = Mock()
                artifact.exercise_xrt.side_effect = [EXERCISE_OK] * (step - 1) + [0]
                loader = Mock()
                loader.GetModuleHandleW.side_effect = [0, 1]
                with patch("sys.platform", "win32"), patch("sys.argv", ["loader", str(self.image)]), \
                        patch("ctypes.WinDLL", create=True, return_value=loader), \
                        patch("ctypes.CDLL", return_value=artifact):
                    with self.assertRaisesRegex(RuntimeError, f"step {step}: exercise_xrt returned 0"):
                        exec(LOADER, {})
                artifact.xl_script_print_uncaught.assert_called_once_with()
                artifact.xl_script_module_unit_checked.assert_not_called()

    def test_windows_exit_after_both_calls(self):
        failed = subprocess.CompletedProcess([], 0xC0000005, b"passed\npassed\n", b"last frame\n")
        result = self.failure("0xC0000005", return_value=failed)
        self.assertEqual(result["exitCode"], failed.returncode)
        self.assertEqual(result["stdout"], "passed\npassed\n")
        self.assertEqual(result["stderr"], "last frame\n")
        self.assertFalse(result["timedOut"])

    def test_signal_after_unload_message(self):
        failed = subprocess.CompletedProcess([], -11, self.output, b"")
        result = self.failure("exit -11", return_value=failed)
        self.assertEqual(result["exitCode"], -11)
        self.assertEqual(result["statusHex"], "0xFFFFFFF5")

    def test_missing_confirmation(self):
        failed = subprocess.CompletedProcess([], 0, b"passed\npassed\n", b"")
        result = self.failure("unexpected output", return_value=failed)
        self.assertEqual(result["exitCode"], 0)
        self.assertFalse(result["timedOut"])

    def test_timeout_with_partial_output(self):
        timeout = subprocess.TimeoutExpired([], 180, output=b"passed\npar", stderr=b"pending")
        result = self.failure("timeout", side_effect=timeout)
        self.assertTrue(result["timedOut"])
        self.assertIsNone(result["exitCode"])
        self.assertIsNone(result["statusHex"])
        self.assertEqual(result["stdout"], "passed\npar")
        self.assertEqual(result["stderr"], "pending")


class SharedEntryTests(unittest.TestCase):
    def test_plain_contract(self):
        self.assertNotIn(EXERCISE_OK, (0, 1))
        self.assertEqual(shared_entry("func main(...) as int\n    return 0\nend\n"),
                         f'export "exercise_xrt" func exercise() as c_int\n    return c_int({EXERCISE_OK})\nend\n')

    def test_preserve_local_helpers_and_calls(self):
        helpers = "func exercise()\nend\nfunc exercise1()\nend\n"
        calls = "\n    exercise()\n    exercise1()\n"
        source = helpers + "func main(...) as int" + calls + "    return 0\nend\n"
        self.assertEqual(shared_entry(source), helpers + 'export "exercise_xrt" func exercise2() as c_int'
                         + calls + f"    return c_int({EXERCISE_OK})\nend\n")

    def test_reject_ambiguous_entry(self):
        with self.assertRaises(ValueError):
            shared_entry("func main(...) as int\n    return 0\nend\n" * 2)

    def test_only_rewrite_main_result(self):
        helper = "func worker() as int\n    return 0\nend\n"
        thread = "    auto job = thread(func() as int\n        return 0\n    end)\n"
        source = helper + "func main(...) as int\n" + thread + "    return 0\nend\n" + helper.replace("worker", "last")
        expected = helper + 'export "exercise_xrt" func exercise() as c_int\n' + thread
        self.assertEqual(shared_entry(source), expected + f"    return c_int({EXERCISE_OK})\nend\n"
                         + helper.replace("worker", "last"))

    def test_helper_success_does_not_mask_failure(self):
        with self.assertRaises(ValueError):
            shared_entry("func main(...) as int\n    return 1\nend\nfunc helper() as int\n    return 0\nend\n")


class SharedFixtureTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.out = Path(temp.name)
        self.source, self.installed = (self.out / root / "leaf" for root in ("src", "pkg"))
        for name, peers in (("leaf", ["a", "b"]), ("a", ["base"]), ("b", ["base"]), ("base", [])):
            self.manifest(name, peers)

    def manifest(self, name, peers):
        content = json.dumps(dict(name=name, dependencies=[dict(name=peer) for peer in peers]))
        for root in (self.source, self.installed):
            folder = root.parent / name
            folder.mkdir(exist_ok=True, parents=True)
            (folder / "xlang.package.json").write_text(content)

    def test_optional_peer(self):
        self.manifest("addon", ["b"])
        self.assertEqual(dependency_names(self.source, self.installed, ["addon", "addon"]),
                         ["base", "b", "addon", "a"])
        self.assertEqual(dependency_names(self.source, self.installed), ["base", "a", "b"])
        with self.assertRaisesRegex(ValueError, "invalid"):
            dependency_names(self.source, self.installed, ["../addon"])
        self.manifest("addon", ["addon"])
        with self.assertRaisesRegex(ValueError, "cyclic"):
            dependency_names(self.source, self.installed, ["addon"])

    def test_shared_diamond(self):
        self.assertEqual(dependency_names(self.source, self.installed), ["base", "a", "b"])
        self.manifest("base", ["leaf"])
        with self.assertRaisesRegex(ValueError, "cyclic"):
            dependency_names(self.source, self.installed)

    def test_stale_manifest(self):
        (self.installed / "xlang.package.json").write_text('{"name":"leaf"}')
        with self.assertRaisesRegex(ValueError, "restage"):
            dependency_names(self.source, self.installed)

    def test_same_directory_helpers(self):
        test = self.source / "test"
        test.mkdir()
        for name in ("retry_loopback.xl", "upgrade_loopback.xl"):
            (test / name).write_text(name)
        imports = ('from "retry_loopback.xl" import retire\n'
                   'import "./upgrade_loopback.xl" as upgrade\n')
        entry, fixtures = stage_fixtures(imports, self.out, self.source, self.installed, [])
        self.assertEqual(fixtures, {(entry.parent / path.name).resolve(): sha256(path) for path in test.iterdir()})
        self.assertTrue(all(path.read_text() == path.name for path in fixtures))

    def test_local_helper_cannot_replace_entry_or_change_directory(self):
        for name in ("consumer.xl", "./CONSUMER.xl", "other/nested.xl", "../retry.xl"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                stage_fixtures(f'import "{name}" as h', self.out, self.source, self.installed, [])

    def test_declared_peer_and_local_imports(self):
        imports = ('from "../../a/examples/identity.xl" import id\n'
                   'import "../examples/wire.xl" as wire\nfrom "./fixtures/server.xl" import serve\n')
        for root in (self.source, self.installed):
            for path in (root.parent / "a/examples/identity.xl", root / "examples/wire.xl"):
                path.parent.mkdir(exist_ok=True, parents=True)
                path.write_bytes(b"lesson")
        (self.source / "test/fixtures").mkdir(parents=True)
        (self.source / "test/fixtures/server.xl").write_bytes(b"test")
        entry, files = stage_fixtures(imports, self.out, self.source, self.installed, ["a"])
        self.assertEqual(len(files), 3)
        self.assertEqual((entry.parent / "../../a/examples/identity.xl").read_bytes(), b"lesson")
        self.assertEqual((entry.parent / "./fixtures/server.xl").read_bytes(), b"test")
        (self.installed / "examples/wire.xl").write_bytes(b"stale")
        with self.assertRaisesRegex(ValueError, "restage"):
            stage_fixtures(imports, self.out, self.source, self.installed, ["a"])

    def test_lesson_identity_with_other_fixtures(self):
        name = "../../../../examples/learn/stdlib/21-tls/tls_lesson_identity.xl"
        imports = f'from "{name}" import lessonClientContext\nimport "./fixtures/server.xl" as server\n'
        local = self.source / "test/fixtures/server.xl"
        local.parent.mkdir(parents=True)
        local.write_bytes(b"server")
        entry, files = stage_fixtures(imports, self.out, self.source, self.installed, [])
        identity = (entry.parent / name).resolve()
        self.assertTrue(identity.is_relative_to(self.out.resolve() / "inputs"))
        self.assertEqual(files[identity], sha256(identity))
        self.assertEqual(files[(entry.parent / "fixtures/server.xl").resolve()], sha256(local))
        with self.assertRaisesRegex(ValueError, "unexpected"):
            stage_fixtures(imports.replace("tls_lesson_identity", "other"), self.out,
                           self.source, self.installed, [])

    def test_lesson_imports_optional_peer_and_its_sibling(self):
        program = 'from "../examples/members.xl" import connect\n'
        for base in (self.source, self.installed):
            files = {
                "leaf/examples/members.xl": 'from "../../a/examples/frame.xl" import frame',
                "a/examples/frame.xl": 'from "payload.xl" import data',
                "a/examples/payload.xl": 'import "frame.xl" as peer',
            }
            for name, body in files.items():
                file = base.parent / name
                file.parent.mkdir(exist_ok=True, parents=True)
                file.write_text(body)
        with self.assertRaisesRegex(ValueError, "unexpected"):
            stage_fixtures(program, self.out, self.source, self.installed, [])
        entry, fixtures = stage_fixtures(program, self.out, self.source, self.installed, ["a"])
        self.assertEqual(len(fixtures), 3)
        for name, body in files.items():
            target = (entry.parents[2] / name).resolve()
            self.assertEqual(target.read_text(), body)
            self.assertEqual(fixtures[target], sha256(target))
        (self.installed.parent / "a/examples/payload.xl").write_text("old version")
        with self.assertRaisesRegex(ValueError, "restage"):
            stage_fixtures(program, self.out, self.source, self.installed, ["a"])

    def test_nested_identity_preserves_import_depth(self):
        name = "../../../../examples/learn/stdlib/21-tls/tls_lesson_identity.xl"
        helper = self.source / "test/common.xl"
        helper.parent.mkdir()
        helper.write_text(f'from "{name}" import lessonClientContext')
        entry, fixtures = stage_fixtures('import "common.xl" as common', self.out, self.source, self.installed, [])
        self.assertIn((entry.parent / name).resolve(), fixtures)
        helper.write_text('from "../examples/../other.xl" import unexpected')
        with self.assertRaisesRegex(ValueError, "unexpected"):
            stage_fixtures('import "common.xl" as common', self.out, self.source, self.installed, [])

    def test_reject_unlisted_imports(self):
        for path in ("../../b/examples/id.xl", "../../../a/examples/id.xl", "../examples/../secret.xl"):
            with self.assertRaisesRegex(ValueError, "unexpected"):
                stage_fixtures(f'import "{path}" as item', self.out, self.source, self.installed, ["a"])


if __name__ == "__main__":
    unittest.main()
