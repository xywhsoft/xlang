"""Mutate each xwork declaration without invoking a tool, agent or model."""

import copy
import unittest

from check_xwork import PACKAGE, RECORDS, SIGNATURES, language_mapping, provider_contract
from inventory_xrt_extlibs import inventory


class WorkContract(unittest.TestCase):
    def setUp(self):
        from stage_xrt_native import header_contract_sha256

        self.modules = {n: [n.upper()] for n in ("xhttp", "xhttp-policy", "xhttp-client", "xllm", "xllm-session")}
        self.files = {"xwork/vendor/xwork.h": "work"}
        peers = {}
        for name, modules in self.modules.items():
            paths = [f"vendor/{name}.h", f"include/xlang_{name.replace('-', '_')}.h"]
            if name == "xllm":
                paths.append("include/xllm_time.h")
            files = {path: f"{name}/{path}" for path in paths}
            self.files.update({key: key for key in files.values()})
            peers[name] = dict(modules=modules, files=files)
        peers["xhttp"]["hostHeader"] = "xhttp_native_host.h"
        self.header = '#define XL6_XWORK_SHA256 "' + header_contract_sha256("work", peers) + '"'

    def test_dependencies(self):
        from check_xwork import verify_work_contract

        verify_work_contract(self.modules, self.files.__getitem__, self.header)
        for path in self.files:
            changed = {**self.files, path: "other"}
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, "xwork"):
                verify_work_contract(self.modules, changed.__getitem__, self.header)
        for name in self.modules:
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "xwork"):
                verify_work_contract({**self.modules, name: []}, self.files.__getitem__, self.header)

    def test_requires_one_canonical_digest(self):
        from check_xwork import verify_work_contract

        for bad in ("", self.header[:-2], self.header + "\n" + self.header,
                    self.header + '\n # define XL6_XWORK_SHA256 "other"'):
            with self.subTest(header=bad), self.assertRaisesRegex(ValueError, "xwork"):
                verify_work_contract(self.modules, self.files.__getitem__, bad)


class CatalogAllocations(unittest.TestCase):
    def test_split_fixed_cost_and_edits(self):
        from check_xwork_allocations import repeated_catalog_counts
        self.assertEqual(repeated_catalog_counts([7, 29, 0], [332, 1489, 0], [16, 67, 0]),
                         dict(requests=2, bytes=9, live=0, setupRequests=5, setupBytes=20))

    def test_reject_leaks_or_inconsistent_slope(self):
        from check_xwork_allocations import repeated_catalog_counts
        for bad in ([332, 1489, 1], [332, 1490, 0], [331, 1489, 0], [1, 2], []):
            with self.subTest(sample=bad), self.assertRaises(ValueError):
                repeated_catalog_counts([7, 29, 0], bad, [16, 67, 0])


class WorkMapping(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = (PACKAGE / "src/xwork.xl").read_text(encoding="utf8")
        header = (PACKAGE / "vendor/xwork.h").read_text(encoding="utf8")
        cls.data = inventory(header.split("#if defined(XWORK_IMPLEMENTATION) && !defined(")[0])

    def test_baseline(self):
        mapping, constants, fields = language_mapping(self.data, self.source)
        self.assertEqual(len(mapping), 217)
        self.assertEqual((len(constants), len(fields)), (179, 10))
        self.assertEqual(constants["XWORK_VERSION_TEXT"], "4.0.0")
        self.assertEqual(set(mapping), set(self.data["functions"]))

    def test_refresh_keeps_the_record_parameter_and_snapshot_entry_point(self):
        for marker in ("subagentDefinitionAt(c_size index, SubagentDefinitionInfo row) as bool",
                       "definitionAt(c_size index, SubagentDefinitionInfo row) as bool",
                       "subagentCatalogSnapshot() as SubagentCatalog?"):
            self.assertEqual(self.source.count(marker), 1)
            with self.subTest(member=marker), self.assertRaises(ValueError):
                language_mapping(self.data, self.source.replace(marker, marker.split(" as ")[0] + " as c_int"))

    def test_draft_recovery_contract(self):
        for marker in ("get streamRetries() as uint64", "get diagnosticLastProgressKind() as c_uchar",
                       "enableDraftRecovery(c_uint streamRetryLimit, bool correctArguments) as bool",
                       "enableStepRecovery(c_uint streamRetryLimit, bool correctArguments) as bool",
                       "allowHeaderEofRecovery() as bool",
                       "modelHeaderEof(xllm.ModelError issue) as bool",
                       "modelToolDraftFault(xllm.ModelError issue) as bool",
                       "modelIdleStream(xllm.ModelError issue) as bool"):
            self.assertIn(marker, self.source)
            with self.subTest(member=marker), self.assertRaises(ValueError):
                language_mapping(self.data, self.source.replace(marker, marker.split(" as ")[0] + " as c_int"))

    def test_skill_and_selection_projections(self):
        mapping, _, _ = language_mapping(self.data, self.source)
        for name, method in (("Search", "searchInto"), ("Expand", "expandTemplate")):
            lines = mapping["xworkSkill" + name]["language"]
            self.assertEqual(len(lines), 2)
            self.assertEqual(sum(f" {method}(" in line for line in lines), 1)
        info = mapping["xworkSkillInfo"]["language"]
        self.assertEqual(len(info), 25)
        for name in ("tool", "argument", "asset", "permission", "mcp", "template", "script"):
            self.assertTrue(any(f" {name}At(c_size index)" in line for line in info))
        restore = mapping["xworkAgentRestoreMcpTool"]["language"]
        self.assertEqual(len(restore), 2)
        self.assertEqual(sum("CancellationToken token" in line for line in restore), 1)
        for marker in ('@c_array_span_field(0,"Text","Bytes",3,"const char*","size_t")',
                       '@c_pack_field(0,"read",1,"owned_callback")',
                       'class SkillRequest @header("xlang_xwork_skill_catalog.h") @lifetime("callback")'):
            with self.subTest(marker=marker), self.assertRaises(ValueError):
                language_mapping(self.data, self.source.replace(marker, ""))

    def test_snapshot_value_mappings(self):
        mapping, _, _ = language_mapping(self.data, self.source)
        for api, pair in (("TaskSnapshotTaskAt", ("taskAt", "statusAt")),
                          ("TaskSnapshotFind", ("find", "statusOf")),
                          ("EventSnapshotAt", ("at", "summaryAt"))):
            lines = mapping["xwork" + api]["language"]
            self.assertEqual(len(lines), 2)
            for method in pair:
                self.assertEqual(sum(f" {method}(" in line for line in lines), 1)

    def test_case_names(self):
        from check_xwork import CONTRACTS, CONTROLS, EXAMPLES
        self.assertFalse(CONTRACTS.keys() & EXAMPLES.keys())
        self.assertFalse((CONTRACTS.keys() | EXAMPLES.keys()) & CONTROLS.keys())

    def test_missing_or_duplicated_declaration(self):
        for line in self.source.splitlines():
            if not line:
                continue
            for new in ("", line + "\n" + line):
                with self.subTest(line=line, duplicate=bool(new)), self.assertRaises(ValueError):
                    language_mapping(self.data, self.source.replace(line, new, 1))

    def test_limited_profiles(self):
        mapping, _, _ = language_mapping(self.data, self.source)
        self.assertEqual({k for k, v in mapping.items() if "scope" in v}, {
            "xworkSkillSearch", "xworkSkillInvoke", "xworkSkillRead",
            "xworkRuntimeSetMcpAuthorizationProvider", "xworkAgentSetProcessOwner",
            "xworkRuntimeRegisterTool", "xworkRuntimeReplaceToolsBySource",
            "xworkAgentRegisterTool", "xworkAgentReplaceToolsBySource",
            "xworkAgentOptionsInit", "xworkAgentConfigInit", "xworkAgentCreate", "xworkAgentCreateWithRuntime"})

    def test_observed_factories_and_callback_lifetime(self):
        rows, _, _ = language_mapping(self.data, self.source)
        for name in ("xworkAgentCreate", "xworkAgentCreateWithRuntime"):
            observed = [decl for decl in rows[name]["language"] if "AgentObserver observe" in decl]
            self.assertEqual(len(observed), 2)
            self.assertEqual(sum("CancellationToken token" in decl for decl in observed), 1)
        marker = 'class AgentEvent @header("xlang_xwork_data.h") @lifetime("callback")'
        with self.assertRaises(ValueError):
            language_mapping(self.data, self.source.replace(marker, marker.replace("callback", "owned")))

    def test_reusable_agent_policy(self):
        rows, constants, _ = language_mapping(self.data, self.source)
        self.assertIn("XWORK_PERMISSION_DENY", constants)
        self.assertIn("XWORK_HOOK_CANCEL", constants)
        for name in ("xworkAgentCreate", "xworkAgentCreateWithRuntime"):
            grouped = [decl for decl in rows[name]["language"] if "AgentCallbacks callbacks" in decl]
            self.assertEqual(len(grouped), 2)
            self.assertEqual(sum("CancellationToken token" in decl for decl in grouped), 1)
        for marker in ('@c_pack_field(0,"permission",1,"owned_callback")',
                       '@c_owned_callback(3,-1,"XL6SessionCallbackOwner",-1)',
                       'class ToolHookEvent @header("xlang_xwork_agent.h") @lifetime("callback")'):
            with self.subTest(marker=marker), self.assertRaises(ValueError):
                language_mapping(self.data, self.source.replace(marker, ""))

    def test_agent_extension_borrowing(self):
        _, constants, _ = language_mapping(self.data, self.source)
        self.assertNotIn("XWORK_AGENT_EXTENSION_MODEL_DISPATCH", constants)
        self.assertIn("XWORK_AGENT_EXTENSION_RUN_PREPARE", constants)
        self.assertIn("XWORK_AGENT_EXTENSION_RUN_FINISHED", constants)
        self.assertIn("XWORK_AGENT_EXTENSION_RECOVERY", constants)
        for marker in ('@c_pack_field(0,"model",4,"owned_callback")',
                       '@c_pack_field(0,"extension",5,"owned_callback")',
                       'class ModelAttempt @header("xlang_xwork_agent.h") @lifetime("callback")',
                       'class ModelRoute @header("xlang_xwork_agent.h") @lifetime("callback")',
                       'class AgentContext @header("xlang_xwork_agent.h") @lifetime("callback")',
                       '@c_result("scope_view",0) get tool()'):
            with self.subTest(marker=marker), self.assertRaises(ValueError):
                language_mapping(self.data, self.source.replace(marker, ""))

    def test_agent_dependencies(self):
        for old, new in [('@c_control(3)', '@c_control(2)'),
                         ('@scope("XL6WorkAgentScope")', ''),
                         ('@c_pack_field(5,"workspace",5,"c_string")', '@c_pack_field(5,"workspace",6,"c_string")'),
                         ("sessions.Session session", "sessions.Session? session"),
                         ("get effects() as uint64", "get effects() as c_uint"),
                         ("bool shouldWake", "c_int shouldWake")]:
            self.assertIn(old, self.source)
            with self.assertRaises(ValueError):
                language_mapping(self.data, self.source.replace(old, new))

    def test_wrong_conversion_or_type(self):
        for old, new in [('@c_pack(3,"XL6WorkOutputFiles",3,2)', '@c_pack(3,"XL6WorkOutputFiles",2,2)'),
                         ("FileRoot directory", "string directory"),
                         ("uint64 maxBytes", "c_size maxBytes"),
                         ('@c_span(1,"const void*","size_t")', '@c_span(0,"const void*","size_t")'),
                         ("get stderrText() as string?", "get stderrText() as string"),
                         ('@c_pack(3,"XL6WorkScheduleText",2,6)', '@c_pack(3,"XL6WorkScheduleText",2,5)'),
                         ("c_uchar value", "c_int value"), ("int64 nextWakeAtUs", "uint64 nextWakeAtUs"),
                         (' @c_result("cstring")', ' @c_result("take_cstr")'),
                         ("@c_output(0)", "@c_output(1)"), ("c_uint code", "c_int code"),
                         ("c_size iMaxEventTextBytes", "c_uint iMaxEventTextBytes"),
                         ("c_uint uAbiVersion", "c_size uAbiVersion")]:
            with self.subTest(old=old):
                self.assertIn(old, self.source)
                with self.assertRaises(ValueError):
                    language_mapping(self.data, self.source.replace(old, new))

    def test_wrong_native_signature(self):
        for decl in (item for group in SIGNATURES.values() for item in group):
            symbol = decl.split("(", 1)[0].split()[-1].lstrip("*")
            data = copy.deepcopy(self.data)
            entry, = data["functions"][symbol]
            entry["declaration"] = entry["declaration"].replace("(", "(unsigned flag, ")
            with self.assertRaises(ValueError):
                language_mapping(data, self.source)

    def test_callback_types_and_inventory(self):
        self.assertEqual(len(self.data["callbacks"]), 20)
        for name in self.data["callbacks"]:
            with self.subTest(callback=name):
                data = copy.deepcopy(self.data)
                proc = data["callbacks"][name][0]
                proc["declaration"] = proc["declaration"].replace(");", ", size_t extra);")
                with self.assertRaisesRegex(ValueError, name):
                    language_mapping(data, self.source)
        for group in ("callbacks", "records"):
            broken = copy.deepcopy(self.data)
            broken[group]["unreviewed"] = [{"kind": "struct", "fieldDeclarations": []}]
            with self.subTest(group=group), self.assertRaises(ValueError):
                language_mapping(broken, self.source)

    def test_wrong_layout(self):
        for record in RECORDS:
            for idx in range(len(self.data["records"][record][0]["fieldDeclarations"])):
                with self.subTest(record=record, idx=idx):
                    data = copy.deepcopy(self.data)
                    data["records"][record][0]["fieldDeclarations"][idx] += "Changed"
                    with self.assertRaises(ValueError):
                        language_mapping(data, self.source)

    def test_ring_and_compiler_scope(self):
        sources = [(PACKAGE / f).read_text(encoding="utf8") for f in
                   ("vendor/xwork.h", "include/xlang_xwork_data.h", "native/xwork.c")]
        provider_contract(*sources)
        for idx, value in [(0, "arrEvents[16]"), (1, "items[16]"), (0, "__atomic_add_fetch"),
                           (0, "xrtPathStat(sProbe"), (0, "MustExist || xrtErrorKind"),
                           (0, "xrtPathStat(Path,true,&D->Before)"), (2, "#undef xrtErrorKind\n#ifdef XL6_WORK_RESTORE_KIND"), (2, "#undef xrtPathStat"),
                           (0, "xrtValueCount(Required)"), (2, "#pragma pop_macro"),
                           (2, "#undef __GNUC__"), (2, "#define __atomic_load_n"), (2, "#include <inttypes.h>")]:
            broken = sources.copy()
            broken[idx] = broken[idx].replace(value, "", 1)
            with self.subTest(value=value), self.assertRaises(ValueError):
                provider_contract(*broken)


if __name__ == "__main__":
    unittest.main()
