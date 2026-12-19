"""Offline regression tests for the ecosystem tools."""
import tempfile
from pathlib import Path
import unittest

from check_eco import test_graph as package_graph, validate_graph
from eco_packages import DEFAULT, SUPPORT, MANIFEST, adapt_expat, assemble, make_lock, select, write_lock

from eco_dashboard import dashboard
from eco_inventory import TARGETS, closure, read, registry_rows


class Inventory(unittest.TestCase):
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

    def test_graph(self):
        lock = read(DEFAULT)
        graph = package_graph(lock)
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
