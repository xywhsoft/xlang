"""Reject signature, dependency, conversion and constant drift in the model pair."""

import copy
import re
import unittest
from unittest.mock import patch

import check_xllm_bench as bench
from check_xllm_host import BINDINGS, PRODUCTS, language_mapping
from inventory_xrt_extlibs import inventory


class ModelBenchmarks(unittest.TestCase):
    def test_session_core_uses_the_first_25_session_operations(self):
        program = (BINDINGS / "xllm-session/bench/workload.xl").read_text(encoding="utf8")
        selectors = re.findall(r'if name == "(\w+)" then mode = (\d+) end', program)
        core = bench.WORKLOADS["xllm-session-core"]
        self.assertEqual(len(core), 25)
        self.assertEqual(len(set(core)), len(core))
        self.assertEqual([(name, str(i)) for i, name in enumerate(core)],
                         [(name, mode) for name, mode in selectors if int(mode) < 25])
        self.assertEqual(bench.WORKLOADS["xllm-session"][:len(core)], core)

    def test_benchmark_source_and_provider_selection(self):
        xl = BINDINGS / "xl"
        for workload, scenarios in bench.WORKLOADS.items():
            package = "xllm-session" if workload in {
                "xllm-session", "xllm-session-core", "xllm-session-loopback", "xllm-session-files"
            } else "xllm"
            root = BINDINGS / package / "bench"
            peers = PRODUCTS if package == "xllm-session" else ("xllm",)
            with self.subTest(workload=workload), patch.object(bench, "check_installed") as check, \
                    patch.object(bench, "measure_installed") as measure:
                bench.measure(xl, root, workload, "dynamic", 7, 128)
                check.assert_called_once_with(xl.parent / "extlibs", peers)
                measure.assert_called_once_with(xl, root, workload, "dynamic", 7, 128,
                                                source=root / "workload.xl", reference=root / "reference.c",
                                                peers=peers, scenarios=scenarios)


class ModelMappings(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.units = {}
        for name in PRODUCTS:
            root = BINDINGS / name
            key = name.replace("-", "_")
            source = (root / f"src/{key}.xl").read_text(encoding="utf8")
            header = (root / f"vendor/{name}.h").read_text(encoding="utf8")
            data = inventory(header.split(f"#if defined({key.upper()}_IMPLEMENTATION) && !defined(")[0])
            cls.units[name] = source, data

    def test_surfaces(self):
        for name, sizes in zip(PRODUCTS, ((72, 119), (98, 71)), strict=True):
            source, data = self.units[name]
            mapping, constants, _ = language_mapping(name, data, source)
            self.assertEqual((len(mapping), len(constants)), sizes)

    def test_shared_engine_create(self):
        source, table = self.units["xllm"]
        mapping, _, _ = language_mapping("xllm", table, source)
        self.assertEqual([row["method"] for row in mapping["xllmClientCreate"]["overloads"]],
                         ["ClientConfig.openBuiltin", "ClientConfig.openClientOn", "ClientConfig.openBuiltinOn",
                          "ClientConfig.openTrustedClient", "ClientConfig.openTrustedBuiltin",
                          "ClientConfig.openTrustedClientOn", "ClientConfig.openTrustedBuiltinOn"])
        for original, bad in (("NetEngine engine", "point engine"), ('@c_const(13)', '@c_const(12)'),
                              ('@c_pack_field(3,"sProxyBypass",12,', '@c_pack_field(3,"sProxyBypass",11,')):
            self.assertIn(original, source)
            with self.assertRaises(ValueError):
                language_mapping("xllm", table, source.replace(original, bad))

    def test_trust_snapshot(self):
        source, table = self.units["xllm"]
        self.assertEqual(source.count("TrustStoreSnapshot trust"), 4)
        for original, bad in (("TrustStoreSnapshot trust", "TrustStore trust"),
                              (", TrustStoreSnapshot trust", ""),
                              ("@factory(6,0,_dropClient)", "@factory(5,0,_dropClient)")):
            self.assertIn(original, source)
            with self.assertRaises(ValueError):
                language_mapping("xllm", table, source.replace(original, bad, 1))

    def test_stream_abi(self):
        source, table = self.units["xllm"]
        mapping, constants, _ = language_mapping("xllm", table, source)
        self.assertEqual([constants["XLLM_EVENT_" + key] for key in (
            "RESPONSE_START", "TEXT_DELTA", "REASONING_DELTA", "TOOL_CALL_DELTA",
            "BLOCK_META", "USAGE", "RESPONSE_DONE")], list(range(7)))
        for symbol in ("xllmClientStart", "xllmClientComplete"):
            self.assertIn("EventHandler onEvent", mapping[symbol]["overloads"][0]["language"])
        for record in ("xllm_event", "xllm_stream_callbacks"):
            damaged = copy.deepcopy(table)
            fields = damaged["records"][record][0]["fieldDeclarations"]
            if record == "xllm_event":
                fields[1] = fields[1].replace("size_t iLen", "uint32_t iLen")
            else:
                fields.reverse()
            with self.assertRaises(ValueError):
                language_mapping("xllm", damaged, source)
        damaged = copy.deepcopy(table)
        proc = damaged["callbacks"]["xllm_event_fn"][0]
        proc["declaration"] = proc["declaration"].replace("const xllm_event*", "xllm_event*")
        with self.assertRaises(ValueError):
            language_mapping("xllm", damaged, source)
        for product, old, new in (("xllm", 'func(StreamEvent) as bool', 'func(StreamEvent) as c_int'),
                                  ("xllm", "c_uint XLLM_EVENT_USAGE", "c_int XLLM_EVENT_USAGE"),
                                  ("xllm", ',-1,"XL6XllmCallbackOwner",0,"first"', ',-1,"XL6XllmCallbackOwner",0'),
                                  ("xllm-session", 'xl6SessionRunEventsDefault', 'xl6SessionRunDefault'),
                                  ("xllm-session", 'xllm.EventHandler onEvent', 'xllm.EventHandler? onEvent')):
            source, table = self.units[product]
            self.assertIn(old, source)
            with self.assertRaises(ValueError):
                language_mapping(product, table, source.replace(old, new))

    def test_operation_hooks(self):
        source, table = self.units["xllm"]
        for record in ("xllm_hooks", "xllm_wire", "xllm_diagnostics"):
            damaged = copy.deepcopy(table)
            fields = damaged["records"][record][0]["fieldDeclarations"]
            fields[2] = fields[2].replace("uint32_t", "uint64_t").replace("char*", "const char*")
            with self.assertRaises(ValueError):
                language_mapping("xllm", damaged, source)
        for before, after in (("xl6XllmRequestSetHooks", "xl6XllmClientSetHooks"),
                              ('"pOnRetry",2', '"pOnRetry",3'),
                              ('@c_owned_callback(5,-1,"XL6XllmCallbackOwner",0)', ""),
                              ('"xllm_wire*" class Wire', '"const xllm_wire*" class Wire'),
                              ("HookTool, c_uint", "HookTool, c_int")):
            self.assertIn(before, source)
            with self.assertRaises(ValueError):
                language_mapping("xllm", table, source.replace(before, after))

    def test_test_call_abi(self):
        source, table = self.units["xllm-session"]
        damaged = copy.deepcopy(table)
        proc = damaged["callbacks"]["xllm_test_call_proc"][0]
        self.assertIn("xllm_response**", proc["declaration"])
        proc["declaration"] = proc["declaration"].replace("xllm_response**", "xllm_response*")
        with self.assertRaises(ValueError):
            language_mapping("xllm-session", damaged, source)
        for before, after in ((',-1,"first"', ',0,"last"'),
                              ('func(TestRequest, TestStream?', 'func(TestRequest, TestStream'),
                              ('TestReply, TestError?', 'TestReply, TestError'),
                              ('"const xllm_request*" class TestRequest', '"xllm_request*" class TestRequest')):
            self.assertIn(before, source)
            with self.assertRaises(ValueError):
                language_mapping("xllm-session", table, source.replace(before, after))

    def test_compaction_callback_abi(self):
        source, table = self.units["xllm-session"]
        damaged = copy.deepcopy(table)
        fields = damaged["records"]["xllm_compaction_ops"][0]["fieldDeclarations"]
        self.assertIn("char** psText", fields[2])
        fields[2] = fields[2].replace("char** psText", "char* psText")
        with self.assertRaises(ValueError):
            language_mapping("xllm-session", damaged, source)
        for before, after in (('CompactionText?, CompactionText?', 'CompactionText, CompactionText?'),
                              ('"pOnCommitted",6,"owned_callback"', '"pOnCommitted",6,"callback"'),
                              ('xllm_compaction_ops",0,7', 'xllm_compaction_ops",0,6'),
                              ('let prefixThroughSequence(uint64', 'let prefixThroughSequence(c_uint')):
            self.assertIn(before, source)
            with self.assertRaises(ValueError):
                language_mapping("xllm-session", table, source.replace(before, after))

    def test_session_hook_lifetime_and_signatures(self):
        source, table = self.units["xllm-session"]
        for record in ("xllm_session_event", "xllm_session_summary", "xllm_session_hooks"):
            damaged = copy.deepcopy(table)
            damaged["records"][record][0]["fieldDeclarations"].reverse()
            with self.assertRaises(ValueError):
                language_mapping("xllm-session", damaged, source)
        for before, after in (('1,"pUserData",2,"optional"', '1,"pUserData",2'),
                              ('"pRenderSummary",1,"owned_callback"', '"pRenderSummary",0,"owned_callback"'),
                              ('@scope("uint8_t")', ''),
                              ('func(RoundSession, SessionEvent)', 'func(Session, SessionEvent)')):
            self.assertIn(before, source)
            with self.assertRaises(ValueError):
                language_mapping("xllm-session", table, source.replace(before, after))

    def test_executor_callbacks_and_outputs(self):
        for product, record in (("xllm", "xllm_executor"), ("xllm", "xllm_executor_ctx"),
                                ("xllm", "xllm_executor_result"), ("xllm-session", "xllm_run_policy"),
                                ("xllm-session", "xllm_run_summary")):
            source, table = self.units[product]
            damaged = copy.deepcopy(table)
            damaged["records"][record][0]["fieldDeclarations"].reverse()
            with self.assertRaises(ValueError):
                language_mapping(product, damaged, source)
        source, table = self.units["xllm-session"]
        for before, after in (('"executeData",3,"callback_user"', '"executeData",2,"callback_user"'),
                              ('"guard",4,"callback"', '"guard",4,"value"'),
                              ('func(RoundSession, c_uint,', 'func(RoundSession, c_int,')):
            self.assertIn(before, source)
            with self.assertRaises(ValueError):
                language_mapping("xllm-session", table, source.replace(before, after))

    def test_no_extra_or_missing_members(self):
        for name, (source, table) in self.units.items():
            for line in source.splitlines():
                if not line.strip() or line == "end":
                    continue
                for replacement in ("", line + "\n" + line):
                    with self.subTest(name=name, line=line, duplicate=bool(replacement)), self.assertRaises(ValueError):
                        language_mapping(name, table, source.replace(line, replacement))

    def test_language_types_and_conversions(self):
        for name, (source, data) in self.units.items():
            for old, new in [(' @c_result("cstring")', ' @c_result("take_cstr")'),
                             (" @c_cstr(0)", ""), (" @no_raise", ""), ("uint64", "int64"),
                             ('@lifetime("owned")', '@lifetime("borrowed")'), ("@c_const(1)", ""),
                             ('_dropPart)', '_dropMessage)'), ('@c_inplace("xllm_part")', ""), ("@c_null(3", "@c_null(2"),
                             ("@c_output(2,1)", "@c_output(2)"), ('"sText"', '"sNativeType"'),
                             ("size_t", "int"), ('@c_output_view(2,"bytes")', ""),
                             ("as string?", "as string"), ("@c_control(0)", ""),
                             ("c_uint", "c_int"), ("@c_field let", "@c_field get"),
                             ("c_double", "c_float"), ('"bHasTopP"', '"bStream"'), ("import xllm", ""), ("@c_ref(0)", ""), ("@c_span(3", "@c_span(2"),
                             ("c_size value", "c_uint value"), ("CancellationToken token", "CancellationToken? token"),
                             ("as SessionSnapshot?", "as SessionSnapshot"), ("xl6SnapshotPolicy", "xl6SessionPolicy"),
                             ("bytes image", "string image"), ("as Session?", "as Session"), ("SessionConfig? overrides=null", "SessionConfig overrides"),
                             ("xllm.ModelProfile profile", "xllm.BuiltinProfile profile"), ("c_uint flags=0", "c_uint flags=1"), ("uint64 context", "c_uint context"),
                             ('@lifetime("caller")', '@lifetime("owned")'), ("private native", "native"),
                             ('@c_text_view(1)', '@c_text_view(0)'), ("Quiet", ""), ('@scope("XL6XllmCompletionCall")', ""),
                             ("@owner(Completion)", "@owner(Client)"), ('"owner_view",0', '"owner_view",1'),
                             ("cstring.take", "string.take"), ("c_ushort", "c_uint"), ('"max"', 'null'),
                             ('"sApiKey"', '"sModel"'), ('"c_string"', '"text_data"'), ("_freeJson", "_json"),
                             ('@c_output_view(3,"bytes")', ""), ("_dropHistory", "_dropMessage"),
                             ("CancellationToken token", "point token"), ("_dropCall", "_dropCompletion"),
                             ("func future() as CallFuture", "func future() as point"),
                             ('@c_result("local_drop") func _dropCallFuture', "func _dropCallFuture"),
                             ("_dropCallFuture)", "_dropCall)"), ("get done() as bool", "get done() as c_int"),
                             ("as Call?", "as Call"), ("SharedMessage message", "Message message"),
                             ("_dropSharedTools", "_dropRequest"), ("_dropRequest", "_dropMessage"), ("transportKind()", "transportCode()"),
                             ("c_size tool", "c_uint tool"), ('"sModel"', '"sId"')]:
                for match in re.finditer(re.escape(old), source):
                    with self.subTest(name=name, at=match.start()), self.assertRaises(ValueError):
                        language_mapping(name, data, source[:match.start()] + new + source[match.end():])

    def test_field_types_and_order(self):
        source, table = self.units["xllm"]
        for key in ("xllm_part", "xllm_tool_call", "xllm_message", "xllm_tool", "xllm_request",
                    "xllm_error", "xllm_error_cause", "xllm_diagnostics", "xllm_model_profile", "xllm_client_config",
                    "xllm_response", "xllm_block", "xllm_usage", "xllm_stats"):
            for index in range(len(table["records"][key][0]["fieldDeclarations"])):
                changed = copy.deepcopy(table)
                changed["records"][key][0]["fieldDeclarations"][index] = "int revised"
                with self.subTest(key=key, at=index), self.assertRaises(ValueError):
                    language_mapping("xllm", changed, source)

    def test_session_fields(self):
        source, table = self.units["xllm-session"]
        for key in ("xllm_session_config", "xllm_session_budget", "xllm_session_stats",
                    "xllm_session_entry_view", "xllm_file_ledger", "xllm_session_tail",
                    "xllm_pending_tool_call", "xllm_session_summary", "xllm_compaction_quality",
                    "xllm_session_restore_options"):
            for index in range(len(table["records"][key][0]["fieldDeclarations"])):
                changed = copy.deepcopy(table)
                changed["records"][key][0]["fieldDeclarations"][index] = "int revised"
                with self.subTest(key=key, at=index), self.assertRaises(ValueError):
                    language_mapping("xllm-session", changed, source)

    def test_c_types_and_arity(self):
        for name, (source, table) in self.units.items():
            mapping, _, _ = language_mapping(name, table, source)
            for function, item in mapping.items():
                signature = item["c"]
                for bad in (signature.replace("XRT_API ", "XRT_API void* "), signature.replace(");", ", char ch);"),
                            signature.replace("(", "(unsigned long ", 1)):
                    with self.subTest(name=name, c=bad), self.assertRaises(ValueError):
                        changed = copy.deepcopy(table)
                        changed["functions"][function][0]["declaration"] = bad
                        language_mapping(name, changed, source)


if __name__ == "__main__":
    unittest.main()
