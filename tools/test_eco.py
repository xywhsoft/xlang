"""Offline regression tests for the ecosystem tools."""
import tempfile
from pathlib import Path
import unittest

from eco_packages import assemble, make_lock, select, write_lock, SUPPORT, MANIFEST

from eco_inventory import closure, registry_rows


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
