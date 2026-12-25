import tempfile
from pathlib import Path
import unittest

from check_xrt_editor import CASES, check_buffer_signature, completion, location, query_overloads
from eco_packages import XRT_BINDINGS


class EditorTests(unittest.TestCase):
    def test_each_package_has_a_real_member_prefix(self):
        self.assertEqual(CASES.keys(), set(XRT_BINDINGS))
        for name, (source, call, symbol) in CASES.items():
            self.assertTrue(source.endswith(".xl"))
            self.assertEqual(call.split(".", 1)[1], symbol.split(".", 1)[1] + "(", name)
        self.assertEqual(CASES["xcron"][1], "crontab.isValid(")

    def test_catalog_coordinates_use_utf16_and_cannot_escape_package(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "win_x64"
            source = root / "extlibs/one/demo.xl"
            source.parent.mkdir(parents=True)
            source.write_text('// hello\nextern "🌏" func field() as int\n', "utf8")
            row = dict(source="release/win_x64/extlibs/one/demo.xl", sourceLine=2)
            result = location(root, "one", row, "field")
            self.assertEqual(result["uri"], source.as_uri())
            self.assertEqual(result["range"]["start"], dict(line=1, character=17))
            self.assertEqual(result["range"]["end"]["character"], 22)
            for path in ("other/demo.xl", "one/../one/demo.xl"):
                with self.assertRaises(ValueError):
                    location(root, "one", dict(row, source="release/win_x64/extlibs/" + path), "field")
            with self.assertRaises(ValueError):
                location(root, "one", dict(row, sourceLine=0), "field")

    def test_completion_must_have_correct_span_and_declaration(self):
        span = dict(start=5, end=7)
        declaration = dict(uri="file:///declaration.xl")
        item = dict(label="isValid", textEdit=dict(newText="isValid", range=span), detail="test",
                    data=dict(declaration=declaration))
        response = dict(available=True, items=[item])
        self.assertEqual(completion(response, "isValid", span, declaration), "test")
        for bad in (dict(response, available=False), dict(response, items=[]), dict(response, items=[item, item])):
            with self.assertRaises(ValueError):
                completion(bad, "isValid", span, declaration)
        with self.assertRaisesRegex(ValueError, "replacement"):
            completion(response, "isValid", dict(start=5, end=8), declaration)
        with self.assertRaisesRegex(ValueError, "target"):
            completion(response, "isValid", span, dict(uri="file:///old.xl"))

    def test_choose_overload_by_declaration_and_check_every_edit(self):
        text = dict(uri="file:///query.xl", range=dict(start=56))
        raw = dict(uri="file:///query.xl", range=dict(start=57))
        span = dict(start=3, end=5)

        def item(target, detail):
            return dict(label="indexOf", data=dict(declaration=target), detail=detail,
                        textEdit=dict(range=span, newText="indexOf"))

        first, second = item(text, "string"), item(raw, "bytes")
        response = dict(available=True, items=[second, first])
        self.assertEqual(completion(response, "indexOf", span, text, (raw,)), "string")
        self.assertEqual(completion(response, "indexOf", span, raw, (text,)), "bytes")
        broken = dict(second, textEdit=dict(range=span, newText="indexOf()"))
        for items in ([first], [first, first], [first, second, first], [first, broken],
                      [first, item(dict(uri="file:///stale.xl"), "bytes")]):
            with self.subTest(items=items), self.assertRaises(ValueError):
                completion(dict(response, items=items), "indexOf", span, text, (raw,))

    def test_buffer_signature_checks_output_slot_and_record(self):
        native = dict(name="xhttp.QueryParams.atInto", returns="QueryFieldInfo",
                      parameters=[dict(name="index", type="c_size"), dict(name="output", type="Buffer")])
        source = dict(native, name="xhttp.QueryParamsIter.nextInto", parameters=native["parameters"][1:])
        call = dict(label="query.atInto(c_size, Buffer) as xhttp.QueryFieldInfo",
                    parameters=[dict(label="c_size"), dict(label="Buffer")])
        detail = "func(c_size,Buffer) as xhttp.QueryFieldInfo"
        check_buffer_signature(native, call, 1, detail)
        check_buffer_signature(source, dict(label="fields.nextInto(Buffer output) as xhttp.QueryFieldInfo",
                                            parameters=[dict(label="Buffer output")]),
                               0, "func(Buffer) as xhttp.QueryFieldInfo")
        wrong = dict(call, parameters=[dict(label="c_size"), dict(label="Buffer input")])
        for args in [(native, call, 0, detail), (native, wrong, 1, detail),
                     (native, dict(call, label="query.atInto(c_size, Buffer) as int"), 1, detail),
                     (native, call, 1, "func(c_size,Buffer) as int"),
                     (dict(native, returns="Other"), call, 1, detail)]:
            with self.subTest(args=args), self.assertRaises(ValueError):
                check_buffer_signature(*args)

    def test_query_overloads_reject_incomplete_and_duplicate_catalogs(self):
        key = ("xhttp", "xhttp.QueryParams.indexOf")
        row = dict(parameters=[dict(type="string")])
        for records in ([], [row], [row, row]):
            with self.subTest(records=records), self.assertRaisesRegex(ValueError, "two overloads"):
                query_overloads(None, {key: records}, None, None)


if __name__ == "__main__":
    unittest.main()
