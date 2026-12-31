"""Cross-check both XRT archive formats with a resident package and one native package."""

import hashlib
import io
import json
from pathlib import Path
import tarfile
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zipfile

import check_xrt_portable as portable
from eco_packages import digest
from xrt_example_browser import source_archive


class PortableTreeTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.runtime = self.root / "kit"
        self.package = self.runtime / "extlibs/xa"
        self.static = self.package / "native/static"
        self.static.mkdir(parents=True)
        acme = self.runtime / "extlibs/xacme"
        acme.mkdir()
        (acme / "xlang.package.json").write_bytes(b'{"name":"xacme"}')
        (self.runtime / "examples").mkdir()
        (self.runtime / "examples/README.md").write_bytes(b"guide")
        (self.package / "native/libxa.so").write_bytes(b"dynamic")
        (self.static / "libxa.a").write_bytes(b"static")
        for kind, folder in (("static", self.static), ("dynamic", self.package)):
            native = dict(platform="linux_x64", version="1", linkage=kind,
                          sha256=hashlib.sha256(kind.encode()).hexdigest())
            if kind == "dynamic":
                native.update(loadName="libxa.so", variants={"static": "native/static/xlang.package.json"})
            manifest = dict(name="xa", version="1", abiVersion="1", dependencies=[], native=native,
                            links=["./libxa.a"] if kind == "static" else [],
                            loadlibs=["../xb/native/libxb.so", "native/libxa.so"] if kind == "dynamic" else [])
            (folder / "xlang.package.json").write_text(json.dumps(manifest), encoding="utf8")
        self.expected = digest(self.runtime)
        bindings = patch.object(portable, "XRT_BINDINGS", ("xa", "xacme"))
        bindings.start()
        self.addCleanup(bindings.stop)

    def archive(self, as_zip=False, extra=None):
        path = self.root / ("test.zip" if as_zip else "test.tar.gz")
        if as_zip:
            with zipfile.ZipFile(path, "w") as archive:
                archive.writestr("kit/xl", b"cli")
                for file in self.runtime.rglob("*"):
                    if file.is_file():
                        archive.write(file, file.relative_to(self.root).as_posix())
        else:
            with tarfile.open(path, "w:gz") as archive:
                archive.add(self.runtime, arcname="kit")
                cli = tarfile.TarInfo("kit/xl")
                cli.size = 3
                cli.mode = 0o755
                archive.addfile(cli, io.BytesIO(b"cli"))
                if extra:
                    archive.addfile(tarfile.TarInfo(extra), io.BytesIO())
        return path

    def test_http_server_and_websocket_consumer_must_match(self):
        # Model a partial update with new, internally consistent archive hashes.
        bindings = ["xhttp-server", "xws-server"]
        for name in bindings:
            target = self.runtime / "extlibs" / name
            (target / "include").mkdir(parents=True)
            (target / "native/static").mkdir(parents=True)
            for rel in ["xlang.package.json", "native/static/xlang.package.json",
                        "native/static/libxa.a", "native/libxa.so"]:
                data = (self.package / rel).read_bytes()
                (target / rel).write_bytes(data.replace(b'"name": "xa"', f'"name": "{name}"'.encode()))
        sdk = "a" * 64
        sources = {}
        for name in ("xhttp", "xhttp-server", "xws", "xws-server"):
            source = self.runtime / f"extlibs/{name}/vendor/{name}.h"
            source.parent.mkdir(parents=True)
            source.write_bytes(name.encode())
            sources[name] = hashlib.sha256(source.read_bytes()).hexdigest()
        server = self.runtime / "extlibs/xhttp-server/include/xhttp_service_host_sha.h"
        consumer = self.runtime / "extlibs/xws-server/include/xws_server_host_sha.h"
        http = (f'#define XL6_XHTTP_SERVICE_XRT_SHA256 "{sdk}"\n'
                f'#define XL6_XHTTP_SERVICE_HTTP_SHA256 "{sources["xhttp"]}"\n'
                f'#define XL6_XHTTP_SERVICE_SHA256 "{sources["xhttp-server"]}"\n')
        ws = (f'#define XL6_XWS_SERVER_XRT_SHA256 "{sdk}"\n'
              f'#define XL6_XWS_SERVER_SOURCE_SHA256 "{sources["xws-server"]}"\n'
              f'#define XL6_XWS_SERVER_XWS_SHA256 "{sources["xws"]}"\n'
              f'#define XL6_XWS_SERVER_XHTTP_SERVER_SHA256 "{sources["xhttp-server"]}"\n'
              f'#define XL6_XWS_SERVER_XHTTP_SHA256 "{sources["xhttp"]}"\n')
        server.write_text(http, encoding="ascii")

        def verify(as_zip):
            portable.check_tree(self.archive(as_zip), "kit", "linux_x64", digest(self.runtime))

        with patch.object(portable, "XRT_BINDINGS", ["xa", "xacme", *bindings]):
            for as_zip in (True, False):
                consumer.write_text(ws, encoding="ascii")
                verify(as_zip)
                runtime_hash = digest(self.runtime)
                header = self.runtime / "include/xrt.h"
                header.parent.mkdir(exist_ok=True)
                header.write_bytes(b"different SDK")
                with self.assertRaisesRegex(ValueError, "XRT SDK"):
                    portable.check_tree(self.archive(as_zip), "kit", "linux_x64", runtime_hash)
                header.unlink()
                for stale, message in [
                    (ws.replace(sources["xhttp-server"], "0" * 64), "xws-server.*xhttp-server"),
                    (ws.replace(sources["xhttp"], "0" * 64), "xws-server.*xhttp implementation"),
                    (ws.replace(sdk, "b" * 64), "XRT SDK"),
                    (ws + ws, "duplicate"),
                ]:
                    consumer.write_text(stale, encoding="ascii")
                    with self.assertRaisesRegex(ValueError, message):
                        verify(as_zip)
                consumer.unlink()
                with self.assertRaisesRegex(ValueError, "missing xws-server"):
                    verify(as_zip)

    def test_checkout_examples_in_both_formats_without_a_guide(self):
        bindings = self.root / "lib/bindings"
        samples = {"xa/examples/start.xl": b"start\n", "xa/examples/helpers/input.xl": b"input\n",
                   "xacme/examples/provider.xl": b"provider\n"}
        for key, data in samples.items():
            for root in (bindings, self.runtime / "extlibs"):
                file = root / key
                file.parent.mkdir(exist_ok=True, parents=True)
                file.write_bytes(data if root == bindings else data.replace(b"\n", b"\r\n"))
        expected = digest(self.runtime)
        hashes = {k: hashlib.sha256(v).digest() for k, v in samples.items()}
        for kind in (False, True):
            result = portable.check_tree(self.archive(kind), "kit", "linux_x64", expected, example_checkout=self.root)
            self.assertEqual(result["checkoutExamples"],
                             dict(files=3, byPackage={"xa": 2, "xacme": 1}, normalizedSha256=portable.tree_digest(hashes)))
        helper = bindings / "xa/examples/helpers/input.xl"
        helper.write_bytes(b"changed\n")
        with self.assertRaisesRegex(ValueError, "example differs.*helpers/input.xl"):
            portable.check_tree(self.archive(), "kit", "linux_x64", expected, example_checkout=self.root)
        helper.unlink()
        (helper.parent / "other.xl").write_bytes(b"input\n")
        with self.assertRaisesRegex(ValueError, "missing .*other.xl.*extra .*input.xl"):
            portable.check_tree(self.archive(), "kit", "linux_x64", expected, example_checkout=self.root)

    def test_hosted_examples_and_stdlib_fixture_must_have_one_source(self):
        samples = {"xmqtt/examples/basic.xl": b"basic", "xmqtt/examples/session.xl": b"live",
                   "xmqtt/examples/tls_lesson_identity.xl": b"lesson"}
        with patch.object(portable, "XRT_BINDINGS", ("xmqtt",)):
            package = self.root / "lib/bindings/xmqtt"
            direct = package / "examples"
            hosted = package / "hosted/examples"
            fixture = self.root / "examples/learn/stdlib/21-tls/tls_lesson_identity.xl"
            direct.mkdir(parents=True)
            hosted.mkdir(parents=True)
            fixture.parent.mkdir(parents=True)
            (direct / "basic.xl").write_bytes(b"basic")
            (hosted / "session.xl").write_bytes(b"live")
            fixture.write_bytes(b"lesson")
            result = portable.compare_examples(samples, self.root)
            self.assertEqual(result["byPackage"], {"xmqtt": 3})
            (hosted / fixture.name).write_bytes(b"lesson")
            with self.assertRaisesRegex(ValueError, "duplicate example"):
                portable.compare_examples(samples, self.root)

    def test_missing_checkout_directory_is_not_a_match(self):
        with self.assertRaisesRegex(ValueError, "no example sources for xa"):
            portable.compare_examples({}, self.root)

    def test_mqtt_guide_must_match_target_even_with_matching_tree_digest(self):
        page = self.runtime / "examples/packages/xmqtt.md"
        page.parent.mkdir()
        linux = "此目录包含 `linux_x64` 的动态库和静态归档。"
        windows = linux.replace("linux_x64", "win_x64")
        for as_zip in (False, True):
            page.write_text("# xmqtt\n\n" + linux, encoding="utf8")
            portable.check_tree(self.archive(as_zip), "kit", "linux_x64", digest(self.runtime))
            for body in (windows, windows + "\n" + linux, ""):
                with self.subTest(as_zip=as_zip, body=body):
                    page.write_text("# xmqtt\n\n" + body, encoding="utf8")
                    with self.assertRaisesRegex(ValueError, "XMQTT guide must describe linux_x64"):
                        portable.check_tree(self.archive(as_zip), "kit", "linux_x64", digest(self.runtime))

    def test_same_tree_in_both_formats(self):
        for kind in (False, True):
            result = portable.check_tree(self.archive(kind), "kit/", "linux_x64", self.expected)
            self.assertEqual((result["packages"], result["staticVariants"], result["files"]), (2, 1, 6))

    def full_archive(self, *, as_zip=False, mode=0o755, extra=None):
        path = self.root / ("full.zip" if as_zip else "full.tar.gz")
        files = {p.relative_to(self.runtime).as_posix(): p.read_bytes()
                 for p in self.runtime.rglob("*") if p.is_file()}
        for k in ("xl", "libxlc.so", "libxl.so", "include/xrt.h", "include/xl_foreign_net.h",
                  "include/xl_foreign_error.h", "LICENSE", "THIRD_PARTY_NOTICES.md", "README.md"):
            files[k] = k.encode()
        inventory = self.root / "files.json"
        inventory.write_text(json.dumps({k: hashlib.sha256(v).hexdigest() for k, v in files.items()}))
        if as_zip:
            with zipfile.ZipFile(path, "w") as handle:
                for key, data in files.items():
                    entry = zipfile.ZipInfo("kit/" + key)
                    entry.external_attr = (mode if key == "xl" else 0o644) << 16
                    handle.writestr(entry, data)
        else:
            with tarfile.open(path, "w:gz") as handle:
                for key, data in files.items():
                    entry = tarfile.TarInfo("kit/" + key)
                    entry.mode = mode if key == "xl" else 0o644
                    entry.size = len(data)
                    handle.addfile(entry, io.BytesIO(data))
                if extra:
                    handle.addfile(tarfile.TarInfo(extra), io.BytesIO())
        return path, inventory

    def peer_fixture(self):
        for path in ("extlibs/xa/src/xa.xl", "extlibs/xa/examples/main.xl",
                     "extlibs/xa/examples/helper.xl", "examples/learn/intro.xl"):
            source = self.runtime / path
            source.parent.mkdir(parents=True, exist_ok=True)
            source.write_text(path, encoding="utf8")
        archive, inventory = self.full_archive()
        peer = self.root / "windows.json"
        rows = json.loads(inventory.read_bytes())
        for name, target in (("xl", "xl.exe"), ("libxl.so", "xl.dll"), ("libxlc.so", "xlc.dll")):
            rows[target] = rows.pop(name)
        rows["extlibs/xa/native/xa.dll"] = rows.pop("extlibs/xa/native/libxa.so")
        peer.write_text(json.dumps(rows))
        return archive, inventory, peer

    def test_compare_cli_sources_with_other_platform(self):
        archive, inventory, peer = self.peer_fixture()
        info = portable.check_tree(archive, "kit", "linux_x64", digest(self.runtime),
                                   inventory=inventory, peer_inventory=peer)
        self.assertEqual(info["peerSources"], dict(platform="win_x64", inventorySha256=digest(peer),
                                                   xlangFiles=4, sdkHeaders=3))
        reverse = portable.compare_sources(json.loads(peer.read_bytes()), "win_x64", inventory)
        self.assertEqual(reverse["platform"], "linux_x64")
        self.assertEqual(reverse["xlangFiles"], 4)

    def test_peer_changes_in_helpers_bindings_lessons_or_headers(self):
        archive, inventory, peer = self.peer_fixture()
        original = json.loads(peer.read_bytes())
        for name in ("extlibs/xa/src/xa.xl", "extlibs/xa/examples/helper.xl",
                     "examples/learn/intro.xl", "include/xrt.h", "include/xl_foreign_net.h",
                     "include/xl_foreign_error.h"):
            peer.write_text(json.dumps({**original, name: "0" * 64}))
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "source differs.*" + name):
                portable.check_tree(archive, "kit", "linux_x64", digest(self.runtime),
                                    inventory=inventory, peer_inventory=peer)
        for name in ("extlibs/xa/examples/main.xl", "extlibs/xa/examples/extra.xl"):
            changed = original.copy()
            if name in changed:
                changed.pop(name)
            else:
                changed[name] = "0" * 64
            peer.write_text(json.dumps(changed))
            with self.assertRaisesRegex(ValueError, "source sets differ"):
                portable.check_tree(archive, "kit", "linux_x64", digest(self.runtime),
                                    inventory=inventory, peer_inventory=peer)

    def test_peer_requires_both_platforms_and_a_verified_local_inventory(self):
        archive, inventory, peer = self.peer_fixture()
        with self.assertRaisesRegex(ValueError, "requires --inventory"):
            portable.check_tree(archive, "kit", "linux_x64", digest(self.runtime), peer_inventory=peer)
        with self.assertRaisesRegex(ValueError, "incomplete CLI inventory"):
            portable.check_tree(archive, "kit", "linux_x64", digest(self.runtime),
                                inventory=inventory, peer_inventory=inventory)
        local = json.loads(inventory.read_bytes())
        inventory.write_text(json.dumps({**local, "libxl.so": "0" * 64}))
        with self.assertRaisesRegex(ValueError, "differs from inventory"):
            portable.check_tree(archive, "kit", "linux_x64", digest(self.runtime),
                                inventory=inventory, peer_inventory=peer)

    def test_complete_cli_inventory(self):
        for as_zip in (False, True):
            archive, inventory = self.full_archive(as_zip=as_zip)
            info = portable.check_tree(archive, "kit", "linux_x64", self.expected, inventory=inventory)
            self.assertEqual((info["files"], info["archiveFiles"]), (6, 15))
            self.assertEqual(info["inventorySha256"], digest(inventory))
            archive, inventory = self.full_archive(as_zip=as_zip, mode=0o644)
            with self.assertRaisesRegex(ValueError, "not executable"):
                portable.check_tree(archive, "kit", "linux_x64", self.expected, inventory=inventory)

    def test_cli_inventory_detects_replacements_and_missing_files(self):
        archive, inventory = self.full_archive()
        files = json.loads(inventory.read_bytes())
        for key in ("libxl.so", "LICENSE", "include/xrt.h", "examples/README.md"):
            inventory.write_text(json.dumps({**files, key: "0" * 64}))
            with self.assertRaisesRegex(ValueError, "differs from inventory"):
                portable.check_tree(archive, "kit", "linux_x64", self.expected, inventory=inventory)
        inventory.write_text(json.dumps({**files, "extra.txt": "0" * 64}))
        with self.assertRaisesRegex(ValueError, "missing archive file"):
            portable.check_tree(archive, "kit", "linux_x64", self.expected, inventory=inventory)
        del files["xl"]
        inventory.write_text(json.dumps(files))
        with self.assertRaisesRegex(ValueError, "incomplete CLI"):
            portable.check_tree(archive, "kit", "linux_x64", self.expected, inventory=inventory)

    def test_rejects_extra_members_and_ambiguous_inventory(self):
        for key in ("kit/xl", "kit/extra.txt", "other/file", "kit/../xl"):
            archive, inventory = self.full_archive(extra=key)
            with self.assertRaisesRegex(ValueError, "unexpected or duplicate"):
                portable.check_tree(archive, "kit", "linux_x64", self.expected, inventory=inventory)
        for invalid in ('{"xl": "x", "xl": "y"}', '{"xl": false}', '[]', '{"../xl": "' + "0" * 64 + '"}'):
            inventory.write_text(invalid)
            with self.assertRaisesRegex(ValueError, "inventory"):
                portable.read_inventory(inventory, "linux_x64")
        inventory.write_text(json.dumps({"xl.exe": "0" * 64, "XL.exe": "1" * 64}))
        with self.assertRaisesRegex(ValueError, "ambiguous Windows"):
            portable.read_inventory(inventory, "win_x64")

    def test_wrong_platform_and_missing_variant(self):
        with self.assertRaisesRegex(ValueError, "dynamic provider"):
            portable.check_tree(self.archive(), "kit", "win_x64", self.expected)
        (self.static / "xlang.package.json").unlink()
        with self.assertRaisesRegex(ValueError, "inventory"):
            portable.check_tree(self.archive(), "kit", "linux_x64", digest(self.runtime))

    def test_independent_tree_and_provider_digests(self):
        (self.static / "libxa.a").write_bytes(b"changed")
        archive = self.archive(True)
        with self.assertRaisesRegex(ValueError, "differ"):
            portable.check_tree(archive, "kit", "linux_x64", self.expected)
        with self.assertRaisesRegex(ValueError, "static provider"):
            portable.check_tree(archive, "kit", "linux_x64", digest(self.runtime))

    def guide(self, entry="xa/examples/main.xl"):
        helper = "xacme/examples/peer.xl"
        relative = "../" * entry.count("/") + helper
        files = {entry: f'import "{relative}"\n'.encode(), helper: b"// helper\n"}
        for key, data in files.items():
            path = self.runtime / "extlibs" / key
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        other = self.runtime / "examples/learn/extlibs/xa/examples/main.xl"
        other.parent.mkdir(parents=True)
        other.write_bytes(b"unrelated")
        examples = [[key.split("/")[0], "extlibs/" + key, 0, "", "ok" if key == entry else None, data.decode()]
                    for key, data in files.items()]
        return files, dict(platform="linux_x64", revision="rev", examples=examples,
                           bundles={"extlibs/" + entry: [list(files), source_archive(files, files)]})

    @staticmethod
    def html(data):
        return '<script id="records" type="application/json">' + json.dumps(data) + '</script>'

    @patch("xrt_example_guide.SUPPORT", {"xacme/examples/peer.xl"})
    def test_downloads_are_limited_to_package_examples(self):
        _, data = self.guide()
        expected = digest(self.runtime)
        (self.runtime / "guide.html").write_text(self.html(data), encoding="utf8")
        for kind in (True, False):
            with self.subTest(as_zip=kind):
                report = portable.check_tree(self.archive(kind), "kit", "linux_x64", expected, guide="guide.html")
                self.assertEqual(report["guide"], dict(programs=1, support=1, multiFile=1))

    def stage(self, expected, cli, examples):
        root = self.runtime / "extlibs"
        packages = {name: dict(count=1, manifestSha256=digest(root / name / "xlang.package.json"))
                    for name in ("xa", "xacme")}
        packages["xa"]["static"] = dict(file="native/static/libxa.a", sha256=digest(self.static / "libxa.a"),
                                         manifestSha256=digest(self.static / "xlang.package.json"))
        return dict(kitSha256=expected, extlibsSha256=digest(root), packages=packages, toolchain={"xl": cli},
                    combinedImports=dict(passed=True, packages=sorted(packages)),
                    revision="rev", examples=examples, passed=2, total=2)

    @patch("xrt_example_guide.SUPPORT", {"xacme/examples/peer.xl"})
    def test_guide_platform_and_revision_must_match(self):
        files, data = self.guide()
        for changes in (dict(platform="win_x64"), dict(revision="other")):
            with self.subTest(changes=changes), self.assertRaisesRegex(ValueError, "guide platform|guide revision"):
                portable.check_downloads(self.html(dict(data, **changes)), files, platform="linux_x64", revision="rev")

    @patch("xrt_example_guide.SUPPORT", {"xacme/examples/peer.xl"})
    def test_staging_metadata_matches_in_both_formats(self):
        files, data = self.guide()
        expected = digest(self.runtime)
        (self.runtime / "guide.html").write_text(self.html(data), encoding="utf8")
        examples = {"extlibs/" + k: dict(sha256=hashlib.sha256(v).hexdigest(), passed=True,
                                          role="support" if "peer" in k else "program")
                    for k, v in files.items()}
        stage = self.stage(expected, hashlib.sha256(b"cli").hexdigest(), examples)
        staged = self.root / "stage.json"
        packages = stage["packages"]
        native = packages["xa"]
        for as_zip in (True, False):
            archive = self.archive(as_zip)

            def verify(row):
                staged.write_bytes(json.dumps(row).encode())
                return portable.check_tree(archive, "kit", "linux_x64", expected,
                                           guide="guide.html", stage_report=staged)

            self.assertEqual(verify(stage)["checkedFiles"], 2)
            guide = self.runtime / "guide.html"
            guide.write_text(self.html(dict(data, platform="win_x64")), encoding="utf8")
            self.archive(as_zip)
            with self.assertRaisesRegex(ValueError, "guide platform"):
                verify(stage)
            guide.write_text(self.html(data), encoding="utf8")
            self.archive(as_zip)
            for changes in (dict(revision="other"), dict(revision=None), dict(extlibsSha256="old"),
                            dict(combinedImports=dict(passed=False, packages=sorted(packages))),
                            dict(combinedImports=dict(passed=True, packages=["xa"])),
                            dict(packages=dict(packages, xacme=dict(packages["xacme"], static={})))):
                with self.subTest(as_zip=as_zip, changes=changes), self.assertRaises(ValueError):
                    verify(dict(stage, **changes))
            for changes in (dict(count=2), dict(manifestSha256="old"), dict(static={}),
                            *(dict(static=dict(native["static"], **{k: "old"})) for k in native["static"])):
                with self.subTest(as_zip=as_zip, changes=changes), self.assertRaises(ValueError):
                    verify(dict(stage, packages=dict(packages, xa=dict(native, **changes))))

    def test_missing_or_nested_guide_is_rejected(self):
        for guide in ["guide.html", "../guide.html", "examples/guide.html"]:
            with self.subTest(guide=guide), self.assertRaisesRegex(ValueError, "guide"):
                portable.check_tree(self.archive(), "kit", "linux_x64", self.expected, guide=guide)

    @patch("xrt_example_guide.SUPPORT", {"xacme/examples/peer.xl"})
    def test_guide_rejects_incomplete_and_stale_downloads(self):
        files, data = self.guide()
        entry, helper = files
        key = "extlibs/" + entry
        stale = {**files, helper: b"// changed"}
        for bundle in ({}, {key: [[entry], source_archive([entry], files)]},
                       {key: [list(files), source_archive(files, stale)]}):
            with self.subTest(bundle=bundle), self.assertRaises(ValueError):
                portable.check_downloads(self.html(dict(data, bundles=bundle)), files)
        data["examples"][0][-1] = "changed"
        with self.assertRaisesRegex(ValueError, "incorrect example"):
            portable.check_downloads(self.html(data), files)

    @patch("xrt_example_guide.SUPPORT", {"xacme/examples/peer.xl"})
    def test_guide_outputs_match_the_exact_reviewed_run(self):
        files, data = self.guide("xa/examples/interop/main.xl")
        expected = digest(self.runtime)
        path = self.runtime / "guide.html"
        path.write_text(self.html(data), encoding="utf8")
        archive = self.archive(True)
        examples = {"extlibs/" + key: dict(sha256=hashlib.sha256(source).hexdigest(), passed=True,
                                            role="support" if "peer" in key else "program")
                    for key, source in files.items()}
        cli = hashlib.sha256(b"cli").hexdigest()
        stage = self.stage(expected, cli, examples)
        staged = self.root / "stage.json"
        staged.write_bytes(json.dumps(stage).encode())
        case = dict(example="interop/main", jit="ok", aot="ok", archiveSha256=hashlib.sha256(b"static").hexdigest())
        runs = dict(revision="rev", stagingSha256=digest(staged), passed=1, total=1, reviewed=True,
                    allPackages=True, packageCount=2, cases={"xa/interop/main": case})
        report = self.root / "runs.json"

        def check(run_data):
            report.write_bytes(json.dumps(run_data).encode())
            return portable.check_tree(archive, "kit", "linux_x64", expected, guide="guide.html",
                                       stage_report=staged, run_report=report)

        result = check(runs)
        self.assertEqual((result["checkedFiles"], result["verifiedOutputs"]), (2, 1))
        for field, value in (("stagingSha256", "old"), ("revision", "old"), ("reviewed", False),
                             ("allPackages", False), ("passed", 0), ("cases", {})):
            with self.subTest(field=field), self.assertRaises(ValueError):
                check({**runs, field: value})
        for changes in (dict(example="main"), dict(jit="changed"), dict(archiveSha256="old"), dict(error="failed")):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                check(dict(runs, cases={"xa/interop/main": dict(case, **changes)}))

        data["examples"][0][4] = "old text"
        path.write_text(self.html(data), encoding="utf8")
        archive = self.archive(True)
        with self.assertRaisesRegex(ValueError, "guide output"):
            check(runs)
        for changes in (dict(toolchain={"xl": "old"}), dict(examples={}), dict(kitSha256="other")):
            staged.write_bytes(json.dumps(dict(stage, **changes)).encode())
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                portable.check_tree(archive, "kit", "linux_x64", expected, guide="guide.html", stage_report=staged)
        for changes in (dict(role="support"), dict(sha256="old"), dict(passed=False)):
            changed = {k: dict(v, **changes) for k, v in examples.items()}
            staged.write_bytes(json.dumps(dict(stage, examples=changed)).encode())
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                portable.check_tree(archive, "kit", "linux_x64", expected, guide="guide.html", stage_report=staged)

    @patch("xrt_example_guide.SUPPORT", {"xacme/examples/peer.xl"})
    def test_separate_guide_checks_the_same_sources_and_outputs(self):
        files, data = self.guide()
        expected = digest(self.runtime)
        guide = self.root / "sidecar.html"
        guide.write_bytes(self.html(data).encode())
        stamp = hashlib.sha256(guide.read_bytes()).hexdigest()
        examples = {"extlibs/" + k: dict(sha256=hashlib.sha256(v).hexdigest(), passed=True,
                                         role="support" if "peer" in k else "program")
                    for k, v in files.items()}
        stage = self.root / "stage.json"
        stage.write_bytes(json.dumps(self.stage(expected, hashlib.sha256(b"cli").hexdigest(), examples)).encode())
        case = dict(example="main", jit="ok", aot="ok", archiveSha256=hashlib.sha256(b"static").hexdigest())
        runs = self.root / "runs.json"
        runs.write_bytes(json.dumps(dict(revision="rev", stagingSha256=digest(stage), passed=1, total=1,
                                         reviewed=True, allPackages=True, packageCount=2,
                                         cases={"xa/main": case})).encode())
        for kind in (True, False):
            archive = self.archive(kind)

            def verify(**kwargs):
                return portable.check_tree(archive, "kit", "linux_x64", expected, guide_file=guide,
                                           stage_report=stage, run_report=runs, **kwargs)

            with self.subTest(as_zip=kind):
                self.assertEqual(verify(guide_sha256=stamp.upper())["verifiedOutputs"], 1)
                self.assertEqual(verify()["guide"], dict(programs=1, support=1, multiFile=1))
                with self.assertRaisesRegex(ValueError, "one guide"):
                    verify(guide="guide.html")
                with self.assertRaisesRegex(ValueError, "SHA-256"):
                    verify(guide_sha256="0" * 64)
                original = guide.read_bytes()
                try:
                    for before, after in [(b'"ok"', b'"bad"'), (b'// helper', b'// stale'),
                                          (b'"linux_x64"', b'"win_x64"')]:
                        self.assertIn(before, original)
                        guide.write_bytes(original.replace(before, after))
                        with self.assertRaises(ValueError):
                            verify()
                finally:
                    guide.write_bytes(original)

    def test_pin_requires_a_guide_and_checks_archive_bytes(self):
        archive = self.archive()
        with self.assertRaisesRegex(ValueError, "digest requires"):
            portable.check_tree(archive, "kit", "linux_x64", self.expected, guide_sha256="0" * 64)
        (self.runtime / "guide.html").write_bytes(b"stale")
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            portable.check_tree(self.archive(), "kit", "linux_x64", self.expected,
                                guide="guide.html", guide_sha256="0" * 64)

    def test_reports_need_the_corresponding_inputs(self):
        with self.assertRaisesRegex(ValueError, "stage report"):
            portable.check_tree(self.archive(), "kit", "linux_x64", self.expected, run_report=self.root)
        with self.assertRaisesRegex(ValueError, "guide"):
            portable.check_tree(self.archive(), "kit", "linux_x64", self.expected, stage_report=self.root)

    def test_duplicate_and_ambiguous_paths(self):
        for name in ("kit/examples/README.md", "kit/extlibs/../examples/extra.xl"):
            with self.assertRaisesRegex(ValueError, "duplicate or noncanonical"):
                portable.check_tree(self.archive(extra=name), "kit", "linux_x64", self.expected)


if __name__ == "__main__":
    unittest.main()
