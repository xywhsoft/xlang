"""Offline regression tests for the ecosystem tools."""
import unittest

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


if __name__ == "__main__":
    unittest.main()
