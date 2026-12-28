import tempfile
from pathlib import Path
import unittest

from check_xrt_editor import (CASES, check_buffer_signature, check_http_signatures, check_member_call,
                              check_publish_signature,
                              completion, http_fields, lesson_members, location, network_lessons, prepared_callbacks,
                              publish_overloads,
                              query_overloads, reconnect)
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

    def test_getter_location_is_distinct_from_a_method(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "win_x64"
            source = root / "extlibs/xllm/props.xl"
            source.parent.mkdir(parents=True)
            source.write_text('extern "🌏" get status() as c_ushort\nfunc status() as int\n', "utf8")
            row = dict(source="release/win_x64/extlibs/xllm/props.xl", sourceLine=1,
                       signature="get xllm.ModelError.status() as c_ushort")
            result = location(root, "xllm", row, "status")
            self.assertEqual(result["range"], dict(start=dict(line=0, character=16), end=dict(line=0, character=22)))
            with self.assertRaises(ValueError):
                location(root, "xllm", dict(row, sourceLine=2), "status")
            with self.assertRaises(ValueError):
                location(root, "xllm", dict(row, signature="status() as int"), "status")

    def test_error_status_requires_one_unsigned_short_getter(self):
        key = ("xllm", "xllm.ModelError.diagnosticResponseStatus")
        row = dict(signature="get " + key[1] + "() as c_ushort", returns="c_ushort", parameters=[])
        for records in ([], [row, row], [dict(row, returns="c_uint")],
                        [dict(row, signature=row["signature"][4:])],
                        [dict(row, parameters=[dict(type="c_uint", name="other")])]):
            with self.subTest(records=records), self.assertRaisesRegex(ValueError, "catalog"):
                lesson_members(None, {key: records}, None, None)

    def test_reset_has_no_result_and_copy_preserves_the_session_alias(self):
        empty = dict(completion="func()", signature="config.reset()")
        method = "xllm_session.SessionConfig.reset"
        check_member_call(method, "config.reset(", empty, [], "")
        with self.assertRaisesRegex(ValueError, "incorrect signature"):
            check_member_call(method, "config.reset(", dict(empty, completion="func() as bool"), [], "")
        copy = dict(completion="func(sessions.SessionConfig) as bool",
                    signature="first.copyConfig(sessions.SessionConfig) as bool")
        method = "xllm_session.Session.copyConfig"
        params = [("output", "SessionConfig")]
        check_member_call(method, "first.copyConfig(", copy, params, "bool")
        for field in copy:
            wrong = {**copy, field: copy[field].replace("sessions.", "")}
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, "incorrect signature"):
                check_member_call(method, "first.copyConfig(", wrong, params, "bool")

    def test_snapshot_refresh_uses_query_input_and_no_return_value(self):
        symbol = "xhttp.QueryParamsSnapshot.replaceFrom"
        name = "fields.replaceFrom("
        params = [("source", "QueryParams")]
        case = dict(completion="func(xhttp.QueryParams)", signature=name + "xhttp.QueryParams)")
        check_member_call(symbol, name, case, params, "")
        for field in case:
            for value in (case[field].replace("xhttp.", ""), case[field].replace("QueryParams", "QueryParamsSnapshot"),
                          case[field] + " as bool"):
                wrong = {**case, field: value}
                with self.subTest(field=field, value=value), self.assertRaisesRegex(ValueError, "incorrect signature"):
                    check_member_call(symbol, name, wrong, params, "")

    def test_provider_lookup_uses_signed_result_and_slot_preserves_its_alias(self):
        method = "xacme.DnsProvider.IndexOf"
        call = method + "("
        lookup = dict(completion="func(string) as int", signature=call + "string name) as int")
        check_member_call(method, call, lookup, [("name", "string")], "int")
        with self.assertRaisesRegex(ValueError, "incorrect signature"):
            unnamed = dict(lookup, signature=call + "string) as int")
            check_member_call(method, call, unnamed, [("name", "string")], "int")
        check_member_call(method, call, dict(unnamed, external=True), [("name", "string")], "int")
        with self.assertRaisesRegex(ValueError, "incorrect signature"):
            check_member_call(method, call, dict(lookup, external=True), [("name", "string")], "int")
        for field in lookup:
            wrong = {**lookup, field: lookup[field].replace("as int", "as c_size")}
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, "incorrect signature"):
                check_member_call(method, call, wrong, [("name", "string")], "int")
        method = "xhttp_server.HttpConnectionSlot.status"
        slot = dict(completion="func() as http.HttpConnectionStatus",
                    signature="slot.status() as http.HttpConnectionStatus")
        check_member_call(method, "slot.status(", slot, [], "HttpConnectionStatus")
        for field in slot:
            wrong = {**slot, field: slot[field].replace("http.", "")}
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, "incorrect signature"):
                check_member_call(method, "slot.status(", wrong, [], "HttpConnectionStatus")

    def test_prepared_callback_type_alias_and_return_type(self):
        factory = dict(completion="func(func()) as xcron.PreparedCallback",
                       signature="xcron.PreparedCallback.open(func()) as xcron.PreparedCallback")
        check_member_call("xcron.PreparedCallback.open", "xcron.PreparedCallback.open(", factory,
                          [("callback", "SchedulerCallback")], "PreparedCallback")
        add = dict(completion="func(string,xcron.PreparedCallback) as uint64",
                   signature="scheduler.addPrepared(string, xcron.PreparedCallback) as uint64")
        parameters = [("expression", "string"), ("entry", "PreparedCallback")]
        check_member_call("xcron.Scheduler.addPrepared", "scheduler.addPrepared(", add, parameters, "uint64")
        for changed in (dict(add, completion="func(string,func()) as uint64"),
                        dict(add, signature=add["signature"].replace("uint64", "int"))):
            with self.assertRaisesRegex(ValueError, "incorrect signature"):
                check_member_call("xcron.Scheduler.addPrepared", "scheduler.addPrepared(", changed,
                                  parameters, "uint64")

    def test_prepared_callback_requires_matching_lesson_and_catalog(self):
        with tempfile.TemporaryDirectory() as temp:
            runtime = Path(temp)
            self.assertEqual(prepared_callbacks(runtime, {}, None, None), {})
            key = ("xcron", "xcron.PreparedCallback.open")
            with self.assertRaisesRegex(ValueError, "missing XCRON"):
                prepared_callbacks(runtime, {key: [{}]}, None, None)
            lesson = runtime / "extlibs/xcron/examples/reuse_callback.xl"
            lesson.parent.mkdir(parents=True)
            lesson.write_text("import xcron", encoding="utf8")
            for records in ([], [{}, {}]):
                with self.assertRaisesRegex(ValueError, "expected one catalog"):
                    prepared_callbacks(runtime, {key: records}, None, None)
            wrong = dict(signature="open()", returns="PreparedCallback", parameters=[])
            with self.assertRaisesRegex(ValueError, "incorrect catalog"):
                prepared_callbacks(runtime, {key: [wrong]}, None, None)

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

    def test_scoped_client_checks_callback_alias_and_tls_slot(self):
        call = "client.HttpClient.scoped("
        callback = "func(client.HttpResolverClient) as bool"
        variants = (("NetEngine", "func(HttpScopedClient) as bool"),
                    ("NetEngine", "TlsClientContext", "func(HttpScopedClient) as bool"))
        params = [(*kinds[:-1], callback) for kinds in variants]
        signatures = [dict(label=call + ", ".join(kinds) + ")", parameters=[dict(label=t) for t in kinds])
                      for kinds in params]
        for index, kinds in enumerate(variants):
            result = dict(signatures=signatures, activeSignature=index, activeParameter=index + 1)
            args = (call, "func(" + ",".join(params[index]) + ")", kinds, "", variants)
            check_http_signatures(result, *args)
            with self.assertRaisesRegex(ValueError, "active signature"):
                check_http_signatures(dict(result, activeSignature=1 - index), *args)
            with self.assertRaisesRegex(ValueError, "incorrect completion"):
                check_http_signatures(result, call, "func(NetEngine,func() as bool)", *args[2:])

    def test_query_append_tuple_and_overloaded_bytes_match(self):
        call = "params.tryParseAppend("
        item = dict(label=call + "string) as (c_int, c_size)", parameters=[dict(label="string")])
        result = dict(signatures=[item], activeSignature=0, activeParameter=0)
        args = (call, "func(string) as (c_int,c_size)", ("string",), "(c_int,c_size)", (("string",),))
        check_http_signatures(result, *args)
        with self.assertRaisesRegex(ValueError, "incorrect signature"):
            check_http_signatures(dict(result, signatures=[dict(item, label=call + "string) as c_int")]), *args)
        call = "fields.matchesAt("
        variants = (("int", "string"), ("int", "string", "string"), ("int", "bytes"), ("int", "bytes", "bytes"))
        signatures = [dict(label=call + ", ".join(kinds) + ") as bool", parameters=[dict(label=t) for t in kinds])
                      for kinds in variants]
        result = dict(signatures=signatures, activeSignature=3, activeParameter=2)
        args = (call, "func(int,bytes,bytes) as bool", variants[3], "bool", variants)
        check_http_signatures(result, *args)
        with self.assertRaisesRegex(ValueError, "active signature"):
            check_http_signatures(dict(result, activeSignature=1), *args)

        for index in (0, 2):
            types = variants[index]
            two = dict(result, activeSignature=index, activeParameter=1)
            args = (call, f"func(int,{types[1]}) as bool", types, "bool", variants)
            check_http_signatures(two, *args)
            with self.assertRaisesRegex(ValueError, "active signature"):
                check_http_signatures(dict(two, activeSignature=2-index), *args)

    def test_network_lessons_reject_missing_or_duplicated_scoped_overloads(self):
        symbol = "xhttp_client.HttpClient.scoped"
        row = dict(parameters=[dict(type="NetEngine"), dict(type="func(HttpScopedClient) as bool")], returns="")
        for items in ([], [row], [row, row]):
            with self.assertRaisesRegex(ValueError, "incorrect catalog"):
                network_lessons(None, {("xhttp-client", symbol): items}, None, None)

    def test_http_signature_must_match_completed_arguments_and_all_variants(self):
        variants = (("string",), ("string", "FormLimits"), ("Buffer",), ("Buffer", "FormLimits"))
        call = "xhttp.FormCodec.measure("

        def signature(*types):
            return dict(label=call + ", ".join(types) + ") as c_size",
                        parameters=[dict(label=t) for t in types])

        items = [signature("string"), signature("string", "xhttp.FormLimits"),
                 signature("Buffer"), signature("Buffer", "xhttp.FormLimits")]
        first = dict(signatures=items, activeSignature=0, activeParameter=0)
        # No preceding argument to distinguish the overloads yet.
        check_http_signatures(first, call, "func(Buffer) as c_size", ("Buffer",), "c_size", variants)
        result = dict(first, activeSignature=3, activeParameter=1)
        detail = "func(Buffer,xhttp.FormLimits) as c_size"
        args = (call, detail, variants[-1], "c_size", variants)
        check_http_signatures(result, *args)
        for change in (dict(activeSignature=1), dict(activeParameter=0), dict(signatures=items[1:]),
                       dict(signatures=[items[2], *items[1:]]),
                       dict(signatures=[dict(items[0], label=call + "string) as int"), *items[1:]])):
            with self.subTest(change=change), self.assertRaises(ValueError):
                check_http_signatures(dict(result, **change), *args)
        with self.assertRaisesRegex(ValueError, "completion"):
            check_http_signatures(result, call, "func(string,xhttp.FormLimits) as c_size", *args[2:])

    def test_http_editor_has_no_argument_and_preserves_the_nullable_return(self):
        signature = dict(label="request.trailers() as xhttp.HttpRequestFields?", parameters=[])
        result = dict(signatures=[signature], activeSignature=0)
        args = ("request.trailers(", "func() as xhttp.HttpRequestFields?", (), "HttpRequestFields?", ((),))
        check_http_signatures(result, *args)
        with self.assertRaisesRegex(ValueError, "active signature"):
            check_http_signatures(dict(result, activeParameter=0), *args)
        with self.assertRaisesRegex(ValueError, "incorrect signature"):
            changed = dict(signature, label=signature["label"][:-1])
            check_http_signatures(dict(result, signatures=[changed]), *args)

    def test_form_catalog_rejects_missing_duplicate_and_changed_measure_overloads(self):
        key = ("xhttp", "xhttp.FormCodec.measure")
        rows = [dict(returns="c_size", parameters=[dict(type=t) for t in types])
                for types in [("string",), ("string", "FormLimits"), ("Buffer",), ("Buffer", "FormLimits")]]
        for records in [[], rows[:3], [*rows[:3], rows[2]], [*rows[:3], dict(rows[3], returns="int")]]:
            with self.subTest(records=records), self.assertRaisesRegex(ValueError, "catalog"):
                http_fields(None, {key: records}, None, None)

    def test_reconnect_needs_both_key_and_identity(self):
        key = ("xwork", "xwork.ModelRoute.enableReconnect")
        for params in [[], ["string"], ["string", "Buffer"]]:
            row = dict(parameters=[dict(type=t) for t in params], returns="bool")
            with self.subTest(params=params), self.assertRaisesRegex(ValueError, "catalog"):
                reconnect(None, {key: [row]}, None, None)

    def test_mqtt_active_signature_must_select_the_payload_and_packet_id(self):
        params = [("output", "Buffer", ""), ("qos", "int", ""), ("topic", "string", ""), ("payload", "bytes", ""),
                  ("packetId", "int", "0"), ("retain", "bool", "false"), ("duplicate", "bool", "false")]
        row = dict(name="xmqtt.publishFrameInto", returns="c_size",
                   parameters=[dict(name=n, type=t, default=d) for n, t, d in params])
        labels = ["Buffer output", "int qos", "string topic", "bytes payload", "int packetId = ...",
                  "bool retain = ...", "bool duplicate = ..."]
        active = dict(label="mqtt.publishFrameInto(" + ", ".join(labels) + ") as c_size",
                      parameters=[dict(label=s) for s in labels])
        detail = "func(Buffer,int,string,bytes,int,bool,bool) as c_size"
        check_publish_signature(row, active, 4, detail, "bytes")
        wrong = dict(active, parameters=[dict(label=s.replace("bytes", "Buffer")) for s in labels])
        changed = dict(row, parameters=[dict(p, default="1") if p["name"] == "packetId" else p
                                        for p in row["parameters"]])
        for args in [(row, wrong, 4, detail), (row, active, 3, detail), (changed, active, 4, detail),
                     (row, active, 4, detail.replace("bytes", "string")),
                     (row, dict(active, label=active["label"].replace("c_size", "int")), 4, detail)]:
            with self.subTest(args=args), self.assertRaises(ValueError):
                check_publish_signature(*args, "bytes")

    def test_mqtt_requires_a_distinct_catalog_row_for_each_payload(self):
        key = ("xmqtt", "xmqtt.publishFrameSize")
        rows = [dict(parameters=[dict(name="payload", type=t)]) for t in ("string", "bytes", "Buffer")]
        for records in ([], rows[:2], [*rows[:2], rows[1]], [*rows, rows[0]]):
            with self.subTest(records=records), self.assertRaisesRegex(ValueError, "three overloads"):
                publish_overloads(None, {key: records}, None, None)

    def test_query_overloads_reject_incomplete_and_duplicate_catalogs(self):
        key = ("xhttp", "xhttp.QueryParams.indexOf")
        row = dict(parameters=[dict(type="string")])
        for records in ([], [row], [row, row]):
            with self.subTest(records=records), self.assertRaisesRegex(ValueError, "two overloads"):
                query_overloads(None, {key: records}, None, None)


if __name__ == "__main__":
    unittest.main()
