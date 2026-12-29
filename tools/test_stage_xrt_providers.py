"""Validate provider selection and packaging without invoking a compiler."""

import argparse
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import stage_xhttp_server_native as server
import stage_xrt_distribution as kit
import stage_xrt_native as hosted
import stage_xrt_providers as native
import xrt_gcov


class ProviderTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.sdk = self.root / "sdk"
        self.sdk.mkdir()
        (self.sdk / "xrt.h").write_bytes(b"header")
        self.header = kit.digest(self.sdk / "xrt.h")
        self.platform = "win_x64" if os.name == "nt" else "linux_x64"

    def test_server_preflight_before_building_dependencies(self):
        inputs = {"xhttp": {"dependencies": []}, "xhttp-server": {"dependencies": ["xhttp"]}}
        path = self.root / "preflight.json"
        work = self.root / "work"
        baseline, expected = server.server_baseline()
        self.assertEqual(expected, native.digest(server.BASELINE))
        with patch.object(server, "BASELINE", path), patch.object(native.subprocess, "run") as run:
            for invalid in (None, b"{", [], dict(baseline, product="xhttp"),
                            dict(baseline, status="pending"), dict(baseline, api={}),
                            dict(baseline, matchedXhttpImports=["xrtA", "xrtA"]),
                            dict(baseline, matchedXhttpImports=[{}])):
                if isinstance(invalid, bytes):
                    path.write_bytes(invalid)
                elif invalid is not None:
                    kit.save(path, invalid)
                with self.subTest(invalid=type(invalid)), self.assertRaisesRegex(ValueError, "xhttp-server"):
                    native.build_all(inputs, {}, self.root / "packages", work, self.root, self.sdk, None)
                self.assertFalse(work.exists())
                run.assert_not_called()

    def test_reject_server_built_with_another_preflight(self):
        work = self.root / "work"
        specs = {"xhttp-server": {"sha256": native.digest(native.BINDINGS / "xhttp-server", binding=True)}}

        def different_report(*args, **kwargs):
            out = work / "xhttp-server"
            out.mkdir()
            kit.save(out / "build.json", {"preflightSha256": "0" * 64})

        with patch.object(native.subprocess, "run", side_effect=different_report):
            with self.assertRaisesRegex(ValueError, "different native preflight"):
                native.build_all({"xhttp-server": {"dependencies": []}}, specs, self.root / "packages",
                                 work, self.root, self.sdk, None)

    def fixture(self, name="xwork"):
        self.package = self.root / name
        self.variant = self.package / "native/static/xlang.package.json"
        self.variant.parent.mkdir(parents=True)
        self.archive = self.variant.parent / "work.a"
        self.image = self.package / "native/work.so"
        self.main = self.package / "xlang.package.json"
        self.source = dict(name=name, version="1", abiVersion="1", dependencies=[])
        self.fixture_bytes()
        self.save()

    def save(self):
        d = dict(platform=self.platform, version="1", linkage="dynamic", singleton=True,
                 loadName=self.image.name, sha256=kit.digest(self.image),
                 variants={"static": "native/static/xlang.package.json"})
        s = dict(platform=self.platform, version="1", linkage="static", sha256=kit.digest(self.archive))
        kit.save(self.main, dict(self.source, native=d, links=[], loadlibs=["native/work.so"]))
        kit.save(self.variant, dict(self.source, native=s, links=["./work.a"]))
        self.build = dict(platform=self.platform, sdkSha256=self.header,
                          manifestSha256=kit.digest(self.main), imageSha256=d["sha256"],
                          variantManifestSha256=kit.digest(self.variant), archiveSha256=s["sha256"])

    def verify(self):
        return native.verify(self.package, self.source, self.header, self.build)

    def test_offline_target_must_match_both_manifests_and_build(self):
        host = self.platform
        self.platform = "linux_x64" if host == "win_x64" else "win_x64"
        self.fixture()
        args = (self.package, self.source, self.header, self.build)
        with self.assertRaisesRegex(ValueError, "platform changed"):
            native.verify(*args)
        with self.assertRaisesRegex(ValueError, "unsupported"):
            native.verify(*args, platform="unspecified")
        with patch.object(native.subprocess, "run") as run:
            checked = native.verify(*args, platform=self.platform)
            self.assertEqual(checked["platform"], self.platform)
            run.assert_not_called()
        with patch.dict(self.build, platform=host), self.assertRaisesRegex(ValueError, "platform changed"):
            native.verify(*args, platform=self.platform)
        for path, field in ((self.main, "manifestSha256"), (self.variant, "variantManifestSha256")):
            self.save()
            manifest = native.read(path)
            manifest["native"]["platform"] = host
            kit.save(path, manifest)
            self.build[field] = kit.digest(path)
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, "platform changed"):
                native.verify(self.package, self.source, self.header, self.build, platform=self.platform)
        self.save()
        self.archive.write_bytes(b"other")
        with self.assertRaisesRegex(ValueError, "binary mismatch"):
            native.verify(self.package, self.source, self.header, self.build, platform=self.platform)

    def test_variants_match_build_and_sdk(self):
        self.fixture()
        self.assertEqual(self.verify()["static"]["file"], "native/static/work.a")
        for key in self.build:
            with self.subTest(key=key), patch.dict(self.build, {key: "wrong"}):
                self.assertRaises(ValueError, self.verify)
        for path in (self.archive, self.image):
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, "binary mismatch"):
                path.write_bytes(b"other")
                self.verify()
            self.fixture_bytes()

    def fixture_bytes(self):
        self.archive.write_bytes(b"archive")
        self.image.write_bytes(b"library")

    def test_variant_cannot_select_unrelated_file_or_dependency(self):
        self.fixture()
        data = native.read(self.variant)
        (self.package / "other.a").write_bytes(self.archive.read_bytes())
        for change in (dict(links=["../../other.a"]), dict(dependencies=[{"name": "xjwt"}]),
                       dict(version="2"), dict(abiVersion="2")):
            with self.subTest(change=change), self.assertRaises(ValueError):
                kit.save(self.variant, dict(data, **change))
                self.build["variantManifestSha256"] = kit.digest(self.variant)
                self.verify()

    def test_linux_deferred_preloads_follow_verified_siblings_in_order(self):
        self.fixture()
        data = native.read(self.main)
        paths, linked = [], {}
        for name in ("xllm-session", "xclient"):
            peer = self.root / name
            image = peer / "native" / (name + ".so")
            image.parent.mkdir(parents=True)
            image.write_bytes(name.encode())
            spec = dict(name=name, version="1", abiVersion="1")
            data["dependencies"].append(spec)
            lib = "native/" + image.name
            paths.append("../" + name + "/" + lib)
            linked[image.name] = kit.digest(image)
            info = dict(platform="linux_x64", linkage="dynamic", singleton=True,
                        loadName=image.name, sha256=linked[image.name])
            kit.save(peer / "xlang.package.json", dict(spec, links=[], loadlibs=[lib], native=info))

        def check(prefix, platform="linux_x64", hashes=linked):
            row = dict(data, loadlibs=[*prefix, "native/work.so"])
            return native.provider_image(self.package, row, platform, linked=hashes)

        self.assertEqual(check(paths), self.image)
        self.assertEqual(check(paths, hashes=None), self.image)
        for prefix in ([], paths[:1], paths[::-1], paths * 2, ["../other/x.so"],
                       ["../xclient/../native/work.so"]):
            with self.subTest(prefix=prefix), self.assertRaises(ValueError):
                check(prefix)
        self.assertRaises(ValueError, check, paths, "win_x64")
        self.assertRaises(ValueError, check, paths, hashes={})
        self.assertRaises(ValueError, check, paths, hashes=dict.fromkeys(linked, "wrong"))
        image.write_bytes(b"stale")
        self.assertRaisesRegex(ValueError, "image mismatch", check, paths)

    def test_specialized_builders(self):
        def command(name):
            return [str(arg) for arg in native.builder(name, "xrt", self.sdk, "packages", "out", "clang")]

        self.assertIn("--with-static", command("xjwt"))
        self.assertIn("--source-adapters", command("xhttp"))
        self.assertNotIn("--source-adapters", command("xhttp-server"))
        self.assertEqual(command("xws-group")[-2:], ["--product", "xws-group"])
        self.assertEqual(command("xmqtt")[-2:], ["--static-clang", "clang"])
        self.assertIn("--host-include", command("xwork"))

    def test_coverage_is_opt_in(self):
        parser = argparse.ArgumentParser()
        xrt_gcov.add_gcov_option(parser)
        self.assertFalse(parser.parse_args([]).gcov)
        self.assertTrue(parser.parse_args(["--gcov"]).gcov)
        self.assertEqual(xrt_gcov.link_flags(False), [])
        self.assertEqual(xrt_gcov.link_flags(True), ["--coverage"])
        for name in set(kit.XRT_BINDINGS) - {"xacme"}:
            self.assertNotIn("--gcov", native.builder(name, "xrt", self.sdk, "packages", "out", "clang"))
            self.assertEqual(xrt_gcov.compile_flags(False, name), [])
            flags = xrt_gcov.compile_flags(True, name)
            self.assertIn("--coverage", flags)
            self.assertIn("-fprofile-update=atomic", flags)
            self.assertEqual("-fno-inline" in flags, name == "xrudp")

    def test_hosted_template_inputs_are_complete_before_build(self):
        sources, hashes = hosted.hosted_templates()
        self.assertEqual(set(sources), {"contract.h", "provider.c", "bootstrap.xl",
                                        "bootstrap.c", "static_bootstrap.c"})
        self.assertEqual(hashes, {name + ".in": native.digest(hosted.TEMPLATES / (name + ".in"))
                                  for name in sources})
        folder = self.root / "xrt_hosted"
        folder.mkdir()
        for name in hashes:
            (folder / name).write_bytes((hosted.TEMPLATES / name).read_bytes())
        work = self.root / "work"
        with patch.object(hosted, "TEMPLATES", folder), patch.object(native.subprocess, "run") as run:
            for name in hashes:
                path = folder / name
                data = path.read_bytes()
                path.unlink()
                with self.subTest(name=name), self.assertRaisesRegex(ValueError, name):
                    native.build_all({"xllm": {"dependencies": []}}, {}, self.root / "packages", work,
                                     self.root, self.sdk, None)
                self.assertFalse(work.exists())
                path.write_bytes(data)
            run.assert_not_called()
            path.write_bytes(b" ")
            with self.assertRaisesRegex(ValueError, "empty XRT host template"):
                hosted.hosted_templates()
            path.write_bytes(bytes([255]))
            with self.assertRaisesRegex(ValueError, "cannot read XRT host template"):
                hosted.hosted_templates()

    def test_changed_template_report_rejected_before_assembly(self):
        def fake_run(command, **kwargs):
            out = command[command.index("--out") + 1]
            out.mkdir()
            (out / "build.json").write_text('{"templates": {"contract.h.in": "different"}}')

        spec = {"sha256": native.digest(native.BINDINGS / "xcron", binding=True)}
        with patch.object(native.subprocess, "run", side_effect=fake_run):
            with self.assertRaisesRegex(ValueError, "xcron built with different XRT host templates"):
                native.build_all({"xcron": {"dependencies": []}}, {"xcron": spec}, self.root / "packages",
                                 self.root / "work", self.root, self.sdk, None)

    def test_mismatched_coverage_report_rejected_before_assembly(self):
        for requested in (False, True):
            with self.subTest(gcov=requested):
                def fake_run(command, **kwargs):
                    self.assertEqual("--gcov" in command, requested)
                    out = command[command.index("--out") + 1]
                    out.mkdir()
                    (out / "build.json").write_text('{"gcov": ' + str(not requested).lower() + '}')

                with patch.object(native.subprocess, "run", side_effect=fake_run):
                    with self.assertRaisesRegex(ValueError, "coverage profile mismatch"):
                        native.build_all({"xcron": {"dependencies": []}},
                                         {"xcron": {"sha256": native.digest(native.BINDINGS / "xcron", binding=True)}},
                                         self.root / "packages", self.root / str(requested), self.root,
                                         self.sdk, None, gcov=requested)

    def test_wrong_mode_or_in_place_build_is_rejected(self):
        for args in ({"mqtt_sdk": self.sdk, "native_sdk": self.sdk},
                     {"native_sdk": self.sdk}):
            with self.assertRaises(ValueError):
                kit.assemble(self.root / "xrt", self.sdk / "out", **args)

    def test_native_build_failure_keeps_output_unpublished(self):
        products = dict.fromkeys(kit.XRT_BINDINGS)
        dest = self.root / "kit"
        with patch.object(kit, "audit", return_value={"products": products}), \
             patch.object(kit, "source_package", return_value={}) as resident, \
             patch.object(native, "build_all", side_effect=RuntimeError("failed")):
            with self.assertRaisesRegex(RuntimeError, "failed"):
                kit.assemble(self.root / "xrt", dest, native_sdk=self.sdk)
        self.assertEqual(resident.call_args.args[0], "xacme")
        self.assertEqual(list(self.root.iterdir()), [self.sdk])


if __name__ == "__main__":
    unittest.main()
