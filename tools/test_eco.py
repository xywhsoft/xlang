"""Offline regression tests for the ecosystem tools."""
import tempfile
from pathlib import Path
import unittest
from unittest.mock import patch

from check_eco import test_graph as package_graph, validate_graph
from eco_abi import INT64_INPUTS, adapt_int64
from eco_packages import DEFAULT, SUPPORT, MANIFEST, XRT_BINDINGS, adapt_expat, assemble, make_lock, select, write_lock

from eco_dashboard import dashboard
from eco_inventory import TARGETS, closure, import_line, inventory, read, registry_rows, sha


class Inventory(unittest.TestCase):
    def test_imports(self):
        self.assertEqual(import_line("xhttp.body"), "import xhttp.body\n")
        self.assertEqual(import_line("xhttp-client"), 'import "xhttp-client" as eco_probe\n')
        for name in ("xhttp..body", "http\nimport foo", 'http"'):
            with self.assertRaises(ValueError):
                import_line(name)

    def test_common_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            sdk = Path(tmp)
            package = sdk / "toolchains/packages/common/xhttp-client"
            package.mkdir(parents=True)
            write_lock(package / MANIFEST, dict(name=package.name, version="1", abiVersion="1", artifact={}))
            visited = set()

            def probe(task):
                _, name, target, _ = task
                visited.add(target)
                return name, target, dict(state="L1")

            with patch("eco_inventory.registry_rows", return_value=[]), patch("eco_inventory.probe", probe):
                report = inventory(sdk, "gcc", "installed", 1)
            row = report["packages"][package.name]
            self.assertEqual(visited, {"commonTcc", *TARGETS})
            self.assertFalse(row["hostPackage"])
            self.assertEqual(row["evidence"]["native"]["state"], "missing")
            self.assertEqual(row["evidence"]["commonTcc"]["state"], "L1")

    def test_dependencies(self):
        packages = {"a": {"dependencies": [{"name": "b", "version": "1"}]},
                    "b": {"version": "1"}}
        self.assertEqual(list(closure(packages, ["a"])), ["b", "a"])
        packages["b"]["version"] = "2"
        with self.assertRaisesRegex(ValueError, "version mismatch"):
            closure(packages, ["a"])
        packages["b"] = {"version": "1", "dependencies": [{"name": "a"}]}
        with self.assertRaisesRegex(ValueError, "a -> b -> a"):
            closure(packages, ["a"])
        del packages["b"]
        with self.assertRaisesRegex(ValueError, "missing a -> b"):
            closure(packages, ["a"])

    def test_registry(self):
        rows = registry_rows("gcc")
        self.assertTrue(any(r["name"] == "tcc.run" and r["capability"] == "embedded.tcc" for r in rows))
        self.assertTrue(any("XRT_MODULE_PATH_SYSTEM" in r["xrtModules"] for r in rows))
        self.assertGreater(sum(r["name"] == "string.contains" for r in rows), 1)
        for kind in ("class", "function", "method", "internal", "implicit", "constant"):
            self.assertTrue(any(r["kind"] == kind for r in rows), kind)


class Packages(unittest.TestCase):
    def test_lock(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp, "src")
            dest = Path(tmp, "sdk")
            pkg = base / "lib"
            pkg.mkdir(parents=True)
            for leaf in SUPPORT:
                (base / leaf).write_bytes(b"support")
            write_lock(pkg / MANIFEST, dict(name="lib", version="1", abiVersion="1",
                                            artifact={"xlSources": ["api.xl"]}))
            (pkg / "api.xl").write_bytes(b"")
            lock = make_lock(base, ["lib"])
            assemble(base, lock, dest)
            self.assertEqual(make_lock(dest, ["lib"]), lock)
            write_lock(dest / "unavailable.json", {"local": "change"})
            with self.assertRaisesRegex(ValueError, "locally changed"):
                assemble(base, lock, dest, update=True)
            write_lock(dest / "unavailable.json", lock["unavailable"])
            (pkg / "api.xl").write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "drift"):
                assemble(base, lock, dest, update=True)
            self.assertEqual((dest / "lib/api.xl").read_bytes(), b"")

    def test_xrt_bindings(self):
        products = read(DEFAULT.parent / "xrt-integration/upstream.json")["products"]
        self.assertCountEqual(XRT_BINDINGS, products.keys())
        lock = read(DEFAULT)
        self.assertTrue(set(products).issubset(lock["roots"]))
        graph = package_graph(lock)
        self.assertEqual(graph["servers"], {"xhttp-server", "xhttp", "xws-server", "xws"})
        self.assertEqual(graph["agents"], {"xllm", "xllm-session", "xwork", "xhttp",
                                           "xhttp-policy", "xhttp-client"})

    def test_graph(self):
        lock = read(DEFAULT)
        graph = package_graph(lock)
        self.assertEqual(graph["http"], {"xhttp"})
        self.assertIn("xmqtt", graph["wire"])
        self.assertIn("xredis", graph["services"])
        self.assertTrue({"mqtt", "redis"}.isdisjoint(lock["packages"]))
        self.assertFalse(any(name.startswith("xhttp.") for name in lock["packages"]))
        sdk = Path("sdk")
        selected = graph["markup"]
        plan = dict(packages=[])
        for name in sorted(selected):
            record = lock["packages"][name]
            plan["packages"].append(dict(name=name, dir=str(sdk / "toolchains/packages/common" / name),
                                         version=record["version"], abiVersion=record["abi"],
                                         dependencies=[d["name"] for d in record["dependencies"]]))

        def validate():
            validate_graph(plan, "markup", graph, lock, sdk)

        validate()
        item = next(p for p in plan["packages"] if p["dependencies"])
        for key, value, message in (("dependencies", [], "edges"), ("dir", "extlibs", "fallback"),
                                    ("version", "wrong", "version"), ("abiVersion", 999, "ABI")):
            original = item[key]
            item[key] = value
            with self.assertRaisesRegex(ValueError, message):
                validate()
            item[key] = original
        plan["packages"].append(item)
        with self.assertRaisesRegex(ValueError, "wrong package graph"):
            validate()
        lock["roots"].append("uncovered")
        with self.assertRaisesRegex(ValueError, "behavior fixture"):
            package_graph(lock)

    def test_dashboard_scope_and_escaping(self):
        report = dict(date="demo", host="test", groups={"markup": ["sample"]}, matrix=[
            dict(target="android_arm64", backend="clang", tests={"markup": dict(level="L3")})])
        states = {t: dict(state="L1") for t in ("native", *TARGETS)}
        states["linux_x64"] = dict(state="failed", diagnostic='"><script>oops</script>')
        inventory = dict(packages={"sample": dict(version="1", evidence=states)}, stdlib=[])
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp, "report.html")
            dashboard(report, inventory, path)
            data = path.read_text(encoding="utf8")
        self.assertIn('class="L3">L3', data)
        self.assertIn('data-platform="android_arm64" data-state="L1"', data)
        self.assertIn('data-groups="markup"', data)
        self.assertIn("&lt;script&gt;oops", data)
        self.assertNotIn("<script>oops", data)

    def test_expat_drift(self):
        with tempfile.TemporaryDirectory() as tmp:
            header = Path(tmp, "expat_config.h")
            data = b"#if defined(__linux__)\n#define HAVE_GETRANDOM 1\n#endif\n"
            header.write_bytes(data)
            with self.assertRaisesRegex(ValueError, "unknown Expat"):
                adapt_expat(header)
            self.assertEqual(header.read_bytes(), data)

    def test_bindings(self):
        with tempfile.TemporaryDirectory() as tmp:
            host, sources, dest = (Path(tmp, name) for name in ("host", "sources", "dest"))
            host.mkdir()
            for name in SUPPORT:
                (host / name).write_bytes(b"support")
            for folder, version in ((host, "old"), (sources, "current")):
                pkg = folder / "xhttp"
                pkg.mkdir(parents=True)
                write_lock(pkg / MANIFEST, dict(name=pkg.name, version=version, abiVersion="1",
                                                artifact={"xlSources": ["api.xl"]}))
                (pkg / "api.xl").write_bytes(version.encode())
            pkg = sources / "xhttp-client"
            pkg.mkdir()
            write_lock(pkg / MANIFEST, dict(name=pkg.name, version="1", abiVersion="1", artifact={},
                                            dependencies=[dict(name="xhttp", version="current")]))
            lock = make_lock(host, [pkg.name], sources)
            assemble(host, lock, dest, bindings=sources)
            self.assertEqual((dest / "xhttp/api.xl").read_bytes(), b"current")
            self.assertEqual((host / "xhttp/api.xl").read_bytes(), b"old")
            self.assertEqual(make_lock(dest, [pkg.name]), lock)
            assemble(dest, lock, Path(tmp, "reexport"))
            (sources / "xhttp" / MANIFEST).unlink()
            with self.assertRaisesRegex(ValueError, "missing"):
                make_lock(host, [pkg.name], sources)

    def test_binding_checkout_line_endings(self):
        with tempfile.TemporaryDirectory() as tmp:
            host, sources, dest = (Path(tmp, name) for name in ("host", "sources", "dest"))
            host.mkdir()
            for name in SUPPORT:
                (host / name).write_bytes(b"support\r\n")
            pkg = sources / "xhttp"
            (pkg / "vendor").mkdir(parents=True)
            write_lock(pkg / MANIFEST, dict(name=pkg.name, version="1", abiVersion="1",
                                            artifact={"xlSources": ["api.xl"]}))
            opaque = {"vendor/xhttp.h": b"vendor\r\n", "vendor/LICENSE": b"license\r\n",
                      "fixture.c": b"\0\r\n", "blob": b"raw\r\n"}
            for name, data in opaque.items():
                (pkg / name).write_bytes(data)
            index = pkg / "vendor/checkpoint-examples.json"
            index.write_bytes(b"{}\r\n")
            source = pkg / "api.xl"
            source.write_bytes(b"export const int n = 1\n")
            lock = make_lock(host, [pkg.name], sources)
            source.write_bytes(b"export const int n = 1\r\n")
            self.assertEqual(make_lock(host, [pkg.name], sources), lock)
            assemble(host, lock, dest, bindings=sources)
            self.assertTrue(source.read_bytes().endswith(b"\r\n"))
            self.assertEqual((dest / "xhttp/vendor/checkpoint-examples.json").read_bytes(), b"{}\n")
            self.assertEqual((dest / "xhttp/api.xl").read_bytes(), b"export const int n = 1\n")
            for name, data in opaque.items():
                self.assertEqual((dest / pkg.name / name).read_bytes(), data)
            self.assertEqual(make_lock(dest, [pkg.name]), lock)
            # The installed copy is checked byte for byte, even for newline-only edits.
            (dest / "xhttp/api.xl").write_bytes(source.read_bytes())
            self.assertNotEqual(make_lock(dest, [pkg.name]), lock)
            with self.assertRaisesRegex(ValueError, "locally changed"):
                assemble(host, lock, dest, update=True, bindings=sources)
            source.write_bytes(b"export const int n = 2\n")
            self.assertNotEqual(make_lock(host, [pkg.name], sources), lock)

    def test_mobile_overlay_survives_group_update(self):
        with tempfile.TemporaryDirectory() as tmp:
            source, dest = Path(tmp, "source"), Path(tmp, "dest")
            (source / "sample").mkdir(parents=True)
            for item in SUPPORT:
                (source / item).write_bytes(b"support")
            write_lock(source / "sample" / MANIFEST, dict(name="sample", version="1", abiVersion="1", artifact={}))
            lock = make_lock(source, ["sample"])
            assemble(source, lock, dest)
            overlay = dest / "mobile"
            overlay.mkdir()
            write_lock(overlay / MANIFEST, dict(name="mobile", version="1", abiVersion="1", artifact={}))
            bridge = overlay / "bridge.c"
            bridge.write_bytes(b"device")
            assemble(source, lock, dest)
            (source / "sample" / "extra.xl").write_bytes(b"updated")
            updated = make_lock(source, ["sample"])
            assemble(source, updated, dest, update=True)
            self.assertEqual(bridge.read_bytes(), b"device")
            self.assertEqual(make_lock(dest, ["sample"]), updated)
            (dest / "unmanaged").mkdir()
            with self.assertRaisesRegex(ValueError, "locally changed"):
                assemble(source, updated, dest, update=True)
            self.assertEqual(bridge.read_bytes(), b"device")

    def test_integer_abi(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp, "clock.c")
            path.write_bytes(b"long long xn_unix_offset(void) { return 0; }\n")
            before = sha(path)
            with self.assertRaisesRegex(ValueError, "unknown"):
                adapt_int64("ntp", path)
            self.assertEqual(before, sha(path))
            expected = Path(tmp, "expected.c")
            expected.write_bytes(b"#include <stdint.h>\nint64_t xn_unix_offset(void) { return 0; }\n")
            with patch.dict(INT64_INPUTS, {"ntp": (before, sha(expected))}):
                adapt_int64("ntp", path)
                adapt_int64("ntp", path)
            self.assertEqual(path.read_bytes(), expected.read_bytes())

    def test_select(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            write_lock(base / MANIFEST, dict(name="lib", artifact={"xlSources": ["api.xl"]},
                                            links=["user32"], dependencies=[]))
            target = dict(target="linux_x64", profiles=["desktop"], requires=["window.x11"],
                          systemLibraries=["X11"], cSources=["linux.c"])
            recipe = dict(format="xlang-targets-1", implementations=[target])
            (base / "linux.c").touch()
            write_lock(base / "xlang.targets.json", recipe)
            with self.assertRaisesRegex(ValueError, "got 0"):
                select(base, "linux_x64", "desktop", set())
            manifest = select(base, "linux_x64", "desktop", {"window.x11"})
            self.assertEqual(manifest["links"], ["X11"])
            self.assertEqual(manifest["artifact"]["xlSources"], ["api.xl"])
            recipe["implementations"].append(target)
            write_lock(base / "xlang.targets.json", recipe)
            with self.assertRaisesRegex(ValueError, "got 2"):
                select(base, "linux_x64", "desktop", {"window.x11"})
            recipe["implementations"].pop()
            target["cSources"] = ["../escape.c"]
            write_lock(base / "xlang.targets.json", recipe)
            with self.assertRaisesRegex(ValueError, "invalid source"):
                select(base, "linux_x64", "desktop", {"window.x11"})


if __name__ == "__main__":
    unittest.main()
