"""Focused tests for the XRT kit graph and declaration accounting."""

from collections import defaultdict
from pathlib import Path
import unittest

from check_xrt_surfaces import SESSION_ALIASES, WS_ATTACH, entries, resolve, shortest_paths, totals, unit_graph


def graph_text(*symbols):
    lines = ["Initial Symbol table:"]
    for number, (name, exported, calls, refs) in enumerate(symbols):
        lines += [f"{name}/{number} ({name})", "  Type: function definition analyzed",
                  "  Visibility: " + ("public" if exported else "no_reorder"),
                  "  Calls: " + calls, "  References: " + refs,
                  "  Called by: other/900", "  Referring: ignored/901"]
    return "\n".join(lines + ["Reclaimed Symbol table:", "garbage/999 (garbage)"])


class SurfaceTests(unittest.TestCase):
    def test_internal_linkage(self):
        graph = {}
        for unit, root, leaf in (("one.c", "start", "a"), ("two.c", "other", "b")):
            text = graph_text((root, True, "finish/1 ", ""), ("finish", False, leaf + "/2", ""),
                              (leaf, True, "", ""))
            graph.update(unit_graph(text, unit))
        self.assertEqual(shortest_paths(graph, {"start"}, {"a", "b"}),
                         {"a": ["start", "one.c:finish", "a"]})

    def test_callback_reference_and_header_inline(self):
        text = graph_text(("inlineFunc", False, "", "dispose/1 (addr) "), ("dispose", True, "", ""))
        graph = unit_graph(text, "public-headers")
        self.assertEqual(graph["inlineFunc"], {"dispose"})

    def test_reject_missing_or_incomplete_graph(self):
        for value in ("", "Initial Symbol table:", graph_text(),
                      graph_text(("start", True, "other/1", ""))):
            with self.subTest(value=value), self.assertRaises(ValueError):
                unit_graph(value, "bad.c")

    def test_optional_node_addresses_do_not_change_links(self):
        graph = graph_text(("entry", True, "inner/1", "cleanup/2 (addr)"),
                           ("inner", False, "cleanup/2", ""), ("cleanup", True, "", ""))
        decorated = graph.replace("(entry)", "(entry) @0x7f030ab1").replace(
            "(inner)", "(inner) @0xC0DE  ").replace("(cleanup)", "(cleanup) @0x42")
        expected = {"entry": {"unit.c:inner", "cleanup"}, "unit.c:inner": {"cleanup"},
                    "cleanup": set()}
        self.assertEqual(unit_graph(graph, "unit.c"), expected)
        self.assertEqual(unit_graph(decorated, "unit.c"), expected)
        with self.assertRaises(ValueError):
            unit_graph(decorated.replace("@0xC0DE", "@0xnot-an-address"), "unit.c")

    def test_constructor_and_named_cleanup(self):
        public, graph = entries({"src.xl": '''
extern "releaseOwned" func _release(point p)
extern "defaults" func _init()
export class Sample
    create()
        _init()
    end
    static func adopt(point p) as cstring
        return cstring.take(p, _release)
    end
end
'''})
        self.assertEqual(public, {"Sample.create", "Sample.adopt"})
        paths = shortest_paths(graph, public, {"releaseOwned", "defaults"})
        self.assertEqual(paths["releaseOwned"], ["Sample.adopt", "_release", "releaseOwned"])
        self.assertEqual(paths["defaults"], ["Sample.create", "_init", "defaults"])

    def test_only_public_roots(self):
        public, graph = entries({"src.xl": '''
extern "hidden" func drop(point p)
export func harmless()
    // drop(p)
    println("cstring.take(s, drop)")
end
'''})
        self.assertFalse(shortest_paths(graph, public, {"hidden"}))

    def test_shared_owners_and_missing_methods(self):
        for source, owner, symbols in (("xws", "xws-client", WS_ATTACH),
                                       ("xllm-session", "xllm", SESSION_ALIASES)):
            first, second = sorted(symbols)
            entry = ({"look"}, {"look": {first}}, {}, {})
            bindings = {source: (set(), defaultdict(set), {}, {}), owner: entry}
            row = resolve(source, symbols, Path(), bindings)
            self.assertEqual(row["paths"], {})
            self.assertEqual(row["shared"][first]["package"], owner)
            self.assertEqual(row["untraced"], [second])
            with self.assertRaises(ValueError):
                resolve(source, {second}, Path(), bindings)

    def test_totals_keep_shared_and_resident_separate(self):
        inputs = {"base": {"declared": 3, "paths": {"a": []}, "untraced": ["b"], "shared": {"c": {}}},
                  "resident": {"declared": 1, "resident": {"d": "D"}}}
        self.assertEqual(totals(inputs), dict(declared=4, paths=1, shared=1, equivalent=0,
                                              resident=1, untraced=1))
        inputs["base"]["declared"] = 4
        with self.assertRaises(ValueError):
            totals(inputs)

    def test_source_only_mqtt_reports_missing(self):
        bindings = {"xmqtt": ({"read"}, {"read": {"decode"}}, {}, {})}
        result = resolve("xmqtt", {"decode", "server"}, Path(), bindings)
        self.assertEqual(result["paths"], {"decode": ["read", "decode"]})
        self.assertEqual(result["untraced"], ["server"])


if __name__ == "__main__":
    unittest.main()
