"""Build the standalone analysis core directly from shared xlang source assets.

Compiler/SDK inputs are prepared under the build output and never changed in
place. This target owns compiler XRT and must not be linked into the XGE-owned
IDE. It does not replace the shipped LS.
"""
from __future__ import annotations
from native_final_c_interop_profile import COHORT as FINAL_COHORT, PINS as FINAL_PINS
from native_c_interop_profile import pins_for as final_active_pins

import argparse
from native_raw_body_overlay import stdlib as derive_raw_stdlib,verify_domains
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from xrt_process_tree_overlay import derive as derive_process_runtime
from xrt_span_pages_overlay import derive as derive_span_runtime
from native_current_unified_profile import COHORT as UNIFIED_COHORT, PINS as UNIFIED_PINS, CORPUS as UNIFIED_CORPUS
from native_c_interop_profile import COHORT as C_INTEROP_COHORT, PINS as C_INTEROP_PINS, pins_for as c_interop_pins, selected as c_interop_selected, CORPUS as C_INTEROP_CORPUS, NEGATIVE_CORPUS as C_INTEROP_NEGATIVE, async_corpus, ASYNC_RESULT_PRIVATE_CORPUS, completion_facts
from native_context_overlay import derive as derive_context_runtime
from native_cancellation_overlay import ir_cancellation, semantic_cancellation
from native_ir_memo_overlay import derive as derive_ir_memo
from native_ir_scan_overlay import derive as derive_ir_scans
from native_type_source_overlay import derive as derive_type_sources
from native_initializer_overlay import derive as derive_initializer_index
from native_parser_ownership_overlay import derive as derive_parser_ownership
from native_frontend_inputs import prepare as prepare_frontend_inputs
from native_identifier_overlay import derive as derive_identifier
from native_field_bindings_overlay import semantic as derive_field_semantic, index as derive_field_index, ir as derive_field_ir
from native_callable_overlay import derive as derive_callable
from native_qualified_type_overlay import derive as derive_qualified_type_ranges

FRONTEND_SOURCES = (
    "src/lexer/xl6_token.c", "src/lexer/xl6_lexer_api.c", "src/lexer/xl6_lexer_gen.c",
    "src/parser/xl6_parser.c", "src/parser/xl6_parser_api.c", "src/ast/xl6_ast.c",
    "src/diag/xl6_diag.c", "src/common/xl6_output.c", "src/common/xl6_console.c",
    "src/sem/xl6_completion.c", "src/compile/xl6_source_report.c",
    "src/compile/xl6_imports.c", "src/compile/xl6_source_overlay.c", "src/compile/xl6_build_inputs.c",
    "src/package/xl6_package.c", "src/stdlib/xl6_stdlib.c", "src/stdlib/xl6_stdlib_data.c",
    "src/type/xl6_type_model.c", "src/sem/xl6_protocol.c", "src/sem/xl6_type_registry.c",
    "src/sem/xl6_sem_docs.c", "src/sem/xl6_sem_field_attrs.c", "src/sem/xl6_sem.c", "src/abi/xl6_callable.c",
    "src/sem/xl6_sem_index.c", "src/ir/xl6_ir.c", "src/ir/xl6_ir_class_identity.c",
)
SERVER_SOURCES = (
    "src/model/workspace.c", "src/services/analysis_context.c", "src/services/workspace_discovery.c",
    "src/protocol/workspace_edit.c",
    "src/services/rename_plan.c",
    "src/services/rename_candidate.c",
    "src/services/semantic_rename.c",
    "src/services/rename_scope.c",
    "src/services/semantic_token_positions.c", "src/protocol/semantic_tokens_wire.c", "src/services/semantic_token_job.c",
    "src/protocol/analysis_context_wire.c", "src/protocol/signature_help.c", "src/services/analysis_catalog.c",
    "src/protocol/lsp_wire.c", "src/protocol/workspace_folders.c", "src/protocol/workspace_symbol_selection.c", "src/protocol/workspace_symbol_wire.c", "src/services/language_check.c", "src/services/language_snapshot.c", "src/services/diagnostic_store.c",
    "src/services/semantic_definition.c", "src/services/project_references.c", "src/services/workspace_symbol_index.c", "src/services/workspace_symbols.c", "src/services/semantic_completion.c", "src/services/c_bridge_map.c",
    "src/services/toolchain.c",
    "src/platform/file_snapshot_posix.c" if sys.platform.startswith("linux") else "src/platform/file_rename.c",
    "src/platform/file_io.c",
    "src/platform/text_file.c",
    "src/platform/process_posix.c" if sys.platform.startswith("linux") else "src/platform/process.c",
    "src/platform/path_posix.c" if sys.platform.startswith("linux") else "src/platform/path.c",
    "src/editor/coordinates.c",
    "src/server/stdio_transport.c", "src/server/xlang_ls.c",
)
CORE_TESTS = ("analysis_context_fault_test", "analysis_context_resolution_test", "analysis_input_view_test", "analysis_context_test", "analysis_check_test", "analysis_check_session_test", "analysis_incremental_check_test", "analysis_semantic_memo_test", "analysis_check_worker_test", "analysis_index_test", "analysis_index_limit_test", "analysis_ir_scan_test", "analysis_stdlib_scan_test", "analysis_overload_scan_test", "analysis_completion_candidates_test", "analysis_ast_clone_test", "analysis_semantic_test", "analysis_completion_session_test", "analysis_folding_test", "analysis_worker_test", "analysis_session_test", "analysis_incremental_syntax_test", "analysis_cursor_syntax_test", "analysis_text_test", "document_sync_test")
CORE_TESTS = ("analysis_completion_import_errors_test", "analysis_native_borrow_test", "analysis_final_annotations_test", "analysis_final_environment_test", *CORE_TESTS)
HOST_TESTS = ("workspace_discovery_test", "workspace_discovery_publish_test", "model_decode_batch_test", "signature_help_test", "analysis_catalog_test", "language_context_test", "semantic_lookup_test", "analysis_index_view_test", "language_input_guard_test", "language_input_import_test", "diagnostic_store_test", "language_definition_proof_test", "snapshot_report_test")
CLIENT_TESTS = ("diagnostic_dependencies_test", "diagnostic_notice_test", "diagnostic_stream_test", "reference_results_test", "workspace_search_result_test")
CLIENT_TEST_SOURCES = ("src/services/diagnostic_dependencies.c", "src/services/diagnostic_notice.c", "src/services/diagnostic_stream.c", "src/services/reference_results.c", "src/services/language_client.c", "src/services/workspace_search_result.c")
CLIENT_TEST_SOURCES += ("src/platform/workspace_edit_files.c",)
CLIENT_TEST_SOURCES += ("src/platform/workspace_edit_spool.c", "src/platform/state_file.c", "src/platform/recovery_store.c", "src/platform/recovery_backup.c")
CLIENT_TEST_SOURCES += ("src/platform/workspace_edit_write.c",)
CLIENT_TEST_SOURCES += ("src/platform/workspace_edit_journal.c",)
CLIENT_TEST_SOURCES += ("src/editor/workspace_edit_positions.c",)
CLIENT_TEST_SOURCES += ("src/platform/file_watch.c",)
HOST_TESTS += CLIENT_TESTS
HOST_TESTS += ("workspace_symbol_navigation_test",)
HOST_TESTS += ("diagnostic_reverse_fault_test",)
NATIVE_INDEX_BYTES = 32 * 1024 * 1024
# Windows and Linux x64 coordinate reuse share these reviewed verifier inputs.
# Re-audit every use of integer text in the typed verifier before extending
# this allowlist. Unknown generated frontends keep full verification.
TYPED_OPERAND_VERIFIER = '990849e15d00031b43999b019f978a45eda533034636362058512335c5f7366b'
TYPED_COORDINATE_VERIFIER = {
    'native_fields/xl6_ir.c': '4c1c10cd92c2265f3f1e3a47f5acdf872c1fd214be1364e7725e79f7719afeae',
    'native_xrt/xrt.h': '1f0cb9492025f66cf2da50903db27b83ba091ce26564c9c3d1b43d177002c00b',
    'frontend-inputs/src/type/xl6_constructor_flow.c': '72c9c5ec52a3a9b485db40b08e013d743fbe274b3c280f13b464b20ea46f91e3',
    'frontend-inputs/src/ir/xl6_ir_class_identity.c': '76738b832cb2da50b018a0b6093abc1a67adcc87a5e9a69aca9c479f3f7aa94d',
}
CORE_TESTS = ("analysis_header_syntax_test", "analysis_semantic_read_values_test", "analysis_semantic_reads_test", "analysis_ir_entity_test", "analysis_entity_versions_test", "analysis_entity_binding_test", "analysis_entity_store_test", "analysis_import_header_test", "analysis_module_graph_test", "analysis_input_topology_test", "analysis_module_store_test", "analysis_process_tree_test", *CORE_TESTS)
CORE_TESTS = ("diagnostic_paths_test", *CORE_TESTS)
CORE_TESTS = ("analysis_entry_cache_test", *CORE_TESTS)
CORE_TESTS = ("analysis_import_names_test", *CORE_TESTS)
CORE_TESTS = ("analysis_index_storage_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_regions_test", *CORE_TESTS)
CORE_TESTS = ("analysis_syntax_storage_test", *CORE_TESTS)
CORE_TESTS = ("analysis_cursor_memo_test", *CORE_TESTS)
CORE_TESTS = ("analysis_call_candidates_test", *CORE_TESTS)
CORE_TESTS = ("analysis_cursor_source_memo_test", *CORE_TESTS)
CORE_TESTS = ("analysis_completion_annotations_test", *CORE_TESTS)
CORE_TESTS = ("analysis_dependency_capture_test", "analysis_ast_tree_test", "analysis_ast_leaf_failure_test", "analysis_ast_leaf_test", "analysis_ast_storage_test", "analysis_ast_replacement_test", *CORE_TESTS)
CORE_TESTS = ("analysis_completion_body_test", *CORE_TESTS)
CORE_TESTS = ("analysis_source_text_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_plan_direct_test", "analysis_check_materialize_test", "analysis_ast_materialize_test", *CORE_TESTS)
CORE_TESTS = ("analysis_call_context_test", *CORE_TESTS)
CORE_TESTS = ("analysis_signature_test", *CORE_TESTS)
CORE_TESTS = ("analysis_input_usage_test", *CORE_TESTS)
CORE_TESTS = ("analysis_dependency_graph_test", *CORE_TESTS)
CORE_TESTS = ("analysis_worker_cache_test", *CORE_TESTS)
CORE_TESTS = ("analysis_worker_cache_fault_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ast_intern_test", *CORE_TESTS)
CORE_TESTS = ("analysis_frontend_cancel_test", *CORE_TESTS)
CORE_TESTS = ("analysis_dependency_session_test", "analysis_dependency_worker_test", *CORE_TESTS)
CORE_TESTS = ("analysis_overlay_owner_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_exit_test", "analysis_ir_memo_test", "analysis_projection_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_exit_range_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_function_exit_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_function_exit_contract_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_type_resource_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_pipeline_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_pipeline_contract_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_pipeline_nodes_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_call_cache_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_call_cache_contract_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_name_cache_test", "analysis_ir_name_cache_contract_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_handle_group_test", "analysis_ir_handle_group_contract_test", *CORE_TESTS)
CORE_TESTS = ("analysis_completion_body_failure_test", *CORE_TESTS)
CORE_TESTS = ("analysis_semantic_proof_test", *CORE_TESTS)
CORE_TESTS = ("analysis_semantic_headers_test", *CORE_TESTS)
CORE_TESTS = ("semantic_coordinates_test", *CORE_TESTS)
CORE_TESTS = ("analysis_function_unit_test", "analysis_function_unit_fault_test", *CORE_TESTS)
CORE_TESTS = ("analysis_completion_unit_test", "analysis_completion_unit_fault_test", *CORE_TESTS)
CORE_TESTS = ("analysis_completion_pool_fault_test", *CORE_TESTS)
CORE_TESTS = ("analysis_topology_clone_fault_test", *CORE_TESTS)
CORE_TESTS = ("analysis_raw_signature_test", "analysis_raw_native_test", "analysis_raw_body_projection_test", *CORE_TESTS)
CORE_TESTS = ("analysis_typed_module_test", "analysis_typed_module_fault_test", "analysis_ir_persistent_test", "analysis_ir_persistent_fault_test", "analysis_ir_node_view_test", *CORE_TESTS)
CORE_TESTS = ("analysis_current_loader_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_callsite_test", *CORE_TESTS)
CORE_TESTS = ("analysis_current_provider_test", *CORE_TESTS)
CORE_TESTS = ("analysis_selection_test", "analysis_selection_projection_test", *CORE_TESTS)
CORE_TESTS = ("analysis_semantic_read_front_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_sparse_decode_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_node_graph_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_table_graph_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_node_link_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_enum_link_test", "analysis_ir_control_link_test", "analysis_ir_call_link_test", "analysis_ir_type_link_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_unit_capture_test", *CORE_TESTS)
CORE_TESTS = ("analysis_typed_identity_test", *CORE_TESTS)
CORE_TESTS = ("analysis_composite_function_test", "analysis_typed_function_test", *CORE_TESTS)
CORE_TESTS = ("analysis_function_index_asset_test", *CORE_TESTS)
CORE_TESTS = ("analysis_index_canonical_test", *CORE_TESTS)
CORE_TESTS = ("analysis_index_canonical_guards_test", *CORE_TESTS)
CORE_TESTS = ("analysis_semantic_final_input_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_input_test", *CORE_TESTS)
CORE_TESTS = ("analysis_semantic_alias_reads_test", *CORE_TESTS)
CORE_TESTS = ("analysis_multifunction_syntax_test", "analysis_multifunction_fault_test", *CORE_TESTS)
CORE_TESTS = ("analysis_type_constructor_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_derived_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_topology_test", "analysis_model_source_test", "analysis_ir_classifier_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_parameters_test", *CORE_TESTS)
CORE_TESTS = ("analysis_function_pool_test", *CORE_TESTS)
CORE_TESTS = ("analysis_ir_capacity_test", *CORE_TESTS)
CORE_TESTS = ("analysis_worker_snapshot_test", "analysis_worker_entry_mode_test", *CORE_TESTS)
CORE_TESTS = ("analysis_semantic_tokens_test", "analysis_semantic_tokens_fault_test", *CORE_TESTS)
CORE_TESTS = ("analysis_identifier_test", *CORE_TESTS)
HOST_TESTS += ("navigation_function_reuse_test", "navigation_function_budget_test", "navigation_cache_test", "semantic_reference_shard_test", "project_references_test", "project_reference_budget_test", "reference_path_index_test")
HOST_TESTS += ("path_identity_batch_test", "reference_capture_test")
HOST_TESTS += ("project_reference_parallel_test",)
HOST_TESTS += ("project_reference_owner_test", "project_reference_owner_fault_test")
HOST_TESTS += ("declaration_symbols_test", "declaration_capture_test")
HOST_TESTS += ("workspace_symbol_index_test",)
HOST_TESTS += ("workspace_symbols_test", "workspace_symbols_public_test", "workspace_symbol_refresh_test", "workspace_symbols_shared_test")
HOST_TESTS += ("lsp_wire_portable_test", "lsp_stdio_transport_test", "workspace_symbol_wire_test", "workspace_symbol_frame_test")
HOST_TESTS += ("language_native_cancel_test",)
HOST_TESTS += ("semantic_tokens_wire_test", "semantic_token_guards_test")
HOST_TESTS += ("semantic_rename_target_test",)
HOST_TESTS += ("semantic_rename_policy_test",)
HOST_TESTS += ("workspace_edit_test", "workspace_edit_fault_test", "workspace_edit_edge_test")
HOST_TESTS += ("workspace_edit_select_test",)
HOST_TESTS += ("file_watch_test", "file_watch_lease_test")
HOST_TESTS += ("workspace_edit_files_test",)
HOST_TESTS += ("workspace_edit_file_export_test", "workspace_edit_spool_test", "workspace_edit_spool_guard_test", "workspace_edit_spool_fault_test")
HOST_TESTS += ("workspace_edit_write_test", "workspace_edit_write_fault_test")
HOST_TESTS += ("workspace_edit_journal_test", "workspace_edit_journal_fault_test")
HOST_TESTS += ("workspace_edit_positions_test", "workspace_edit_positions_fault_test")
HOST_TESTS += ("semantic_field_binding_test",)
HOST_TESTS += ("semantic_completion_wire_test",)
HOST_TESTS += ("rename_scope_test", "rename_provider_test")
HOST_TESTS += ("project_rename_scope_test",)
HOST_TESTS += ("project_rename_workspace_test",)
HOST_TESTS += ("workspace_reference_frame_test",)
HOST_TESTS += ("semantic_rename_identifier_test",)
HOST_TESTS += ("project_rename_identifier_test",)
HOST_TESTS += ("semantic_generic_navigation_test",)
CORE_TESTS += ("analysis_qualified_type_ranges_test",)
HOST_TESTS += ("semantic_dispatch_family_test", "semantic_callable_family_test")
HOST_TESTS += ("semantic_reference_graph_test", "reference_graph_capture_test")
HOST_TESTS += ("semantic_type_graph_test",)
HOST_TESTS += ("semantic_reference_merge_test", "project_reference_family_test")
HOST_TESTS += ("semantic_family_references_test", "project_family_references_test")
HOST_TESTS += ("rename_plan_test", "project_rename_plan_test", "project_rename_at_test")
HOST_TESTS += ("project_prepare_rename_test",)
HOST_TESTS += ("rename_candidate_test",)
HOST_TESTS += ("language_input_batch_test",)
CLIENT_TEST_SOURCES += ("src/services/edit_request.c", "src/services/edit_request_scope.c", "src/services/edit_call.c", "src/services/rename_evidence.c", "src/services/edit_candidate.c")
CLIENT_TEST_SOURCES += ("src/services/edit_controller.c",)
CLIENT_TEST_SOURCES += ("src/services/source_jobs.c",)
HOST_TESTS += ("semantic_binding_check_test",)
HOST_TESTS += ("analysis_frozen_check_test",)
HOST_TESTS += ("project_rename_recheck_test", "project_rename_result_test", "project_rename_input_import_test", "project_rename_provider_test")
HOST_TESTS += ("analysis_report_index_test",)


def sha(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(64 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()


def prepare_native_index(frontend: Path, output: Path) -> tuple[Path, Path, dict]:
    from native_index_overlay import index
    return index(frontend, output)


def prepare_native_ir(frontend: Path, output: Path) -> tuple[Path, Path, dict]:
    """Index iteration candidates without changing shared cleanup/verify rules."""
    original = frontend / 'src/ir/xl6_ir.c'
    body = original.read_bytes()
    from native_current_ir_overlay import derive as current_ir,PHASE_IR_DIGESTS
    if hashlib.sha256(body).hexdigest() in PHASE_IR_DIGESTS:
        # Admit the corrected current IR only with its complete audited
        # AST/parser/index/type/XRT cohort. Other service guards are separate.
        return current_ir(frontend,output,phases=True)
    if hashlib.sha256(body).hexdigest() != '6022b348ecb5ec0dc79eac881a4e51cb6dc227daa210f730bcdf27a191aad2d0':
        raise ValueError('shared IR changed; audit cleanup/plan/call candidates, scope-proof purity and phase mutation boundaries')
    if sha(frontend / 'src/ir/xl6_ir.h') != 'ec58343edcf43d97aba95b94bc3fb3d3a163ec4fc593ae0b064a09c3eac4ff3a':
        raise ValueError('shared IR layout changed; audit raw node ownership and exact type-prefix fields')
    type_model = frontend / 'src/type/xl6_type_model.c'
    type_sha = 'fdf35faa5dc2366a0625317d70cc82dbe8031762fcb7c81439e99a3a8de2a051'
    if sha(type_model) != type_sha:
        raise ValueError('shared alias/type model changed; audit raw IR environment region independence')
    type_ids = frontend / 'src/type/xl6_type_id.h'
    type_ids_sha = 'ae843f553ba8e4feda829a829c05fa5f524abafa2fc75946293f3abea012aca0'
    if sha(type_ids) != type_ids_sha:
        raise ValueError('shared symbol/type identity domains changed; audit tagged lexical symbol slots and exact fact types')
    source = body.decode('utf-8').replace('\r\n', '\n')
    source,scan_seams = derive_ir_scans(source)
    compiled = output / 'frontend/xl6_ir.c'
    source = ir_cancellation(source)
    source = derive_initializer_index(source)
    source = derive_ir_memo(source)
    source += '\n#include "analysis/frontend_ir_exit_range.inc"\n'
    source += '\n#include "analysis/frontend_ir_function_exit.inc"\n'
    compiled.write_text(source, encoding='utf-8', newline='\n')
    return original, compiled, dict(source=str(original), sourceSha256=hashlib.sha256(body).hexdigest(),
        compiledSource=str(compiled), compiledSha256=sha(compiled),
        change='bounded nominal-declaration candidates, cleanup/plan/call-origin indexes and per-verification scope proofs; shared rules retained',
        rawFunctionRegions='lexical-relative keys with zero sentinel;current AST region/target rebinding;exact fact-type trees',
        initializerLookup='phase-local lazy nondecreasing declaration proof;lower-bound first match;original unordered/absent-scope fallback;no allocation or cached ABI results',
        callOriginVerification='existing phase-local sorted origin/physical-index candidates; preserve prior-index limit, original predicates and first diagnostics; original linear fallback',
        auditedDependencies={str(type_model):type_sha,str(type_ids):type_ids_sha},
        lexicalSymbols='source/range-proven per-function declaration slots;separate entity/global NAME identities;tagged raw nodes/dependencies/writes bind current original IDs;fact types and type-pool prefix exact',
        cancellation='cooperative node/phase/verify points; partial child lists and owned incoming counts unwind through audited cleanup',
        auditedSeams=scan_seams, indexBytes=16 * 1024 * 1024, planIndexBytes=8 * 1024 * 1024,
        scopeProofBytes=1024 * 1024, callIndexBytes=8 * 1024 * 1024, typeLookupBytes=8 * 1024 * 1024,
        regionIndexBytes=8 * 1024 * 1024)


def prepare_native_sem(frontend: Path, output: Path, *, _current_unit_probe=False) -> tuple[Path, Path, dict]:
    """Keep function rules in their original TU, add opt-in immutable memos."""
    original = frontend / 'src/sem/xl6_sem.c'
    body = original.read_bytes()
    cohort_dependencies = {}
    if _current_unit_probe:
        from native_index_overlay import profile
        profile(frontend)
    # Reuse depends on the checker's side effects and cross-declaration reads,
    # not just stable patch locations. Require an explicit audit on upgrades.
    audited = 'd4f19af32f1732126913b99717a6b1b2d38d92f343b60828786b62d2a7d8183a'
    c_interop = c_interop_selected(frontend)
    unified = sha(original)==UNIFIED_PINS['src/sem/xl6_sem.c']
    current = c_interop or unified or sha(original)=='407ca4e51cbc7889b535cbe591f7f823f59131cd179aa285073c034c6796e0b0'
    if current:
        # Normal admission binds the audited reads, declaration effects and
        # registry records to their whole current include/SDK cohort. Private
        # historical component probes retain their separately recorded assets.
        if not _current_unit_probe:
            from native_current_semantic_profile import profile
            cohort_dependencies = profile(frontend)
        audited = (c_interop_pins(frontend)['src/sem/xl6_sem.c'] if c_interop else
                   UNIFIED_PINS['src/sem/xl6_sem.c'] if unified else
                   '407ca4e51cbc7889b535cbe591f7f823f59131cd179aa285073c034c6796e0b0')
    if hashlib.sha256(body).hexdigest() != audited:
        raise ValueError('shared semantic checker changed; audit memo context/identity/side-effect assumptions')
    registry = frontend / 'src/sem/xl6_type_registry.c'
    registry_sha = 'a0c37403f28d8a29ac4589e1dd78344a0d5fa2c8051ba2ead0209b9e0a228583'
    if current: registry_sha = 'f8be2409dc6188091d831a68df657b64b6911d07b197736796d74ce2379260ba'
    if c_interop: registry_sha = final_active_pins(frontend)['src/sem/xl6_type_registry.c']
    if sha(registry) != registry_sha:
        raise ValueError('shared type registry changed; audit generic identity reservation replay')
    registry_header = frontend / 'src/sem/xl6_type_registry.h'
    registry_header_sha = 'f5967cce13c1d6051cf0c5c716e422e2865c69c5fd3451b39cbad95e642cd8a3'
    if current: registry_header_sha = '27f0415459b060075b8e18a677e9c05d7460412ef5d908a86dc10d519f30ccd1'
    if c_interop: registry_header_sha = final_active_pins(frontend)['src/sem/xl6_type_registry.h']
    if sha(registry_header) != registry_header_sha:
        raise ValueError('shared type registry fields changed; audit complete observed type records')
    ast = frontend / 'src/ast/xl6_ast.c'
    ast_sha = 'adf07bc08b6e6949fe1bb6095e373d130df205535e9e2fa1662d2cc7b4c65035'
    if current: ast_sha = 'b8bbafaed7b469232b73f6256282607f4644eb605fb1aa7a636bf123143cf026'
    if c_interop: ast_sha = final_active_pins(frontend)['src/ast/xl6_ast.c']
    if sha(ast) != ast_sha:
        raise ValueError('shared AST source/range ownership changed; audit synthetic type origins')
    source = body.decode('utf-8').replace('\r\n', '\n')
    begin = ('    for ( i = 0; i < root->childCount; ++i ) {\n'
             '        XL6_AstNode* child = root->children[i];\n'
             '        if ( child->kind == XL6_AST_FUNC || child->kind == XL6_AST_ASYNC_FUNC ) {')
    changes = {
        'static XL6_SymbolId xl6SemReserveSymbolId(\n': 'static XL6_SymbolId xlsSemReserveSymbolIdOriginal(\n',
        '} XL6_SemContext;': '    int xlsSignature;\n} XL6_SemContext;\n#include "analysis/frontend_context.h"\n#include "analysis/frontend_sem.inc"\n#include "analysis/signature_internal.h"\nstatic int xlsSemSignatureCaptureCall(XL6_SemContext*,XL6_AstNode*);\nstatic int xlsSemSignatureOffer(XL6_SemContext*,const XL6_AstNode*,const XL6_AstNode*,const char*);',
        'static int xl6SemCheckFunc(XL6_SemContext* ctx, XL6_AstNode* node)\n{':
            'static int xlsSemCheckFuncOriginal(XL6_SemContext* ctx, XL6_AstNode* node)\n{',
        begin: '    xlsSemMemoBegin(&ctx);\n' + begin,
    }
    for old, new in changes.items():
        if source.count(old) != 1:
            raise ValueError('shared semantic memo seam changed; audit: ' + old)
        source = source.replace(old, new)
    # Observe actual global lookup results and every root-function lookup family.
    # Original predicates/order/mutations stay in their original bodies.
    old='static XL6_Symbol* xl6ScopeFindLocal(XL6_Scope* scope, const char* name)\n{'
    if source.count(old)!=1:raise ValueError('semantic global-name observation seam changed')
    source=source.replace(old,old.replace('xl6ScopeFindLocal','xlsSemScopeFindLocalOriginal'))
    read_hooks={'xl6SemFindFunctionValueFunc':'name','xl6SemHasFunctionNamed':'name',
        'xl6SemFindExplicitGenericFunc':'name',
        'xl6SemResolveFutureNamedCallbackType':'callbackExpr ? callbackExpr->text : NULL'}
    for name,arg in read_hooks.items():
        import re
        pattern=r'(static [^;{}]*\b'+name+r'\([^;{}]*\)\n\{)'
        found=list(re.finditer(pattern,source))
        if len(found)!=1:raise ValueError('semantic declaration read hook changed: '+name)
        at=found[0].end();source=source[:at]+'\n    xlsSemReadsName(ctx,'+arg+');'+source[at:]
    old='static int xl6SemCheckExportSymbolUnique(XL6_SemContext* ctx, XL6_AstNode* node)\n{'
    if source.count(old)!=1:raise ValueError('semantic export visibility observation seam changed')
    source=source.replace(old,old+'\n    xlsSemReadsUnknown(ctx);')
    # New calls observe the fixed-array registry lookup and the resolved alias
    # constructor's canonical type. A registry addition changes GlobalState;
    # the existing exact before/after guard then declines function replay.
    type_queries = 74 if c_interop else 72 if unified else 71 if current else 62
    if source.count('xl6TypeRegistryFind(')!=type_queries:
        raise ValueError('semantic type lookup calls changed; audit declaration read coverage')
    source=source.replace('xl6TypeRegistryFind(', 'xlsSemReadTypeFind(')
    if current:
        # This consumer reads kind and an alias declaration target only. All
        # other callers retain complete live TypeInfo observations.
        alias_start=source.index('static const XL6_AstNode* xl6SemAliasTargetType(')
        alias_end=source.index('\nstatic ',alias_start+1)
        alias=source[alias_start:alias_end]
        lookup='xlsSemReadTypeFind(&ctx->types, typeNode->text)'
        if alias.count(lookup)!=1:
            raise ValueError('native alias target reads changed; audit projected dependencies')
        line='    typeInfo = '+lookup+';'
        if alias.count(line)!=1:
            raise ValueError('native alias target statement changed')
        projected=('#ifdef XLS_NATIVE_AST_PACKAGE_FIELDS\n'
                   '    typeInfo = xlsSemReadAliasFind(&ctx->types, typeNode->text);\n'
                   '#else\n'+line+'\n#endif')
        source=source[:alias_start]+alias.replace(line,projected,1)+source[alias_end:]
    start = source.index('static int xl6SemCheckOverloadConflicts(XL6_SemContext* ctx)\n{')
    end = source.index('\nstatic int xl6SemIsExternCDecl(', start)
    conflict = source[start:end]
    conflict_changes = {
        '    for ( i = 0; i < ctx->root->childCount; ++i ) {':
            '    xls_sem_overload_scan scan=xlsSemOverloadBegin(ctx->root,NULL);\n'
            '    for ( i = 0; i < ctx->root->childCount; ++i ) {',
        '        for ( j = i + 1; j < ctx->root->childCount; ++j ) {':
            '        for ( j = xlsSemOverloadNext(&scan,i,ctx->root->childCount);\n'
            '              j < ctx->root->childCount; j = xlsSemOverloadNext(&scan,j,ctx->root->childCount) ) {',
        '    return ok;': '    xlsSemOverloadEnd(&scan);\n    return ok;',
    }
    for old, new in conflict_changes.items():
        if conflict.count(old) != 1:
            raise ValueError('shared overload candidate seam changed; audit: ' + old)
        conflict = conflict.replace(old, new)
    source = source[:start] + '#include "analysis/frontend_sem_overload.inc"\n' + conflict + source[end:]
    start = source.index('static void xl6SemCompletionNames(XL6_SemContext* ctx)\n{')
    end = source.index('\nstatic void xl6SemCompletionMembers(', start)
    completion = source[start:end]
    completion_changes = {
        ' XL6_Scope* scope;XL6_CompletionQuery* q=ctx->completionQuery;size_t i,j;':
            ' XL6_Scope* scope;XL6_CompletionQuery* q=ctx->completionQuery;size_t i,j;\n'
            ' int namespaceQuery=xlsFrontendNamespaceActive();\n'
            ' xmap heads={0};xls_sem_overload_scan scan=xlsSemOverloadBegin(ctx->root,&heads);\n'
            ' xls_type_alias_scope aliasScope;xlsSemCompletionTypesBegin(&aliasScope,ctx->root);',
        '   if (!xl6SemCompletionSymbolAllowed(ctx,sym)) continue;':
            '   if (!xl6SemCompletionSymbolAllowed(ctx,sym)) continue;\n'
            '   if (namespaceQuery&&!xlsFrontendNamespaceCount(sym->name)) continue;',
        '  if (xl6ScopeFind(ctx->scope,info->name)) continue;':
            '  if (xl6ScopeFind(ctx->scope,info->name)) continue;\n'
            '  if (namespaceQuery&&!xlsFrontendNamespaceCount(info->name)) continue;',
        '    for (j=0;j<ctx->root->childCount&&!q->error;++j) {':
            '    for (j=xlsSemOverloadFirst(&scan,&heads,sym->name,ctx->root->childCount);\n'
            '         j<ctx->root->childCount&&!q->error;j=xlsSemOverloadNext(&scan,j,ctx->root->childCount)) {',
        '  xl6CompletionAdd(q,info->name,"type",info->decl?info->decl->semanticSymbolId:0,info->decl,xl6SemCompletionType(ctx,type));xl6AstFree(type);\n }\n}':
            '  xl6CompletionAdd(q,info->name,"type",info->decl?info->decl->semanticSymbolId:0,info->decl,xl6SemCompletionType(ctx,type));xl6AstFree(type);\n }\n'
            ' xlsFrontendTypeAliasEnd(&aliasScope);\n'
            ' xrtMapUnit(&heads);xlsSemOverloadEnd(&scan);\n}',
    }
    for old, new in completion_changes.items():
        if completion.count(old) != 1:
            raise ValueError('shared completion candidate seam changed; audit: ' + old)
        completion = completion.replace(old, new)
    source = source[:start] + completion + source[end:]
    # Only candidate iteration changes. Function names/root membership stay
    # fixed during the audited root-body pass; signatures remain live reads.
    resolver = 'static XL6_AstNode* xl6SemResolveCallFuncEx('
    if source.count(resolver) != 1:
        raise ValueError('shared call resolver include seam changed; audit')
    source = source.replace(resolver, '#include "analysis/frontend_sem_calls.inc"\n' + resolver)
    for name in ['xl6SemResolveCallFuncEx', 'xl6SemResolveExplicitGenericCallFunc']:
        start = source.index('static XL6_AstNode* ' + name + '(')
        end = source.index('\nstatic ', start + 1)
        call_body = source[start:end]
        old = '    for ( i = 0; i < ctx->root->childCount; ++i ) {'
        if call_body.count(old) != 1:
            raise ValueError('shared call candidate loop changed; audit: ' + name)
        call_body = call_body.replace(old, '    for ( i = xlsSemCallFirst(ctx,name); i < ctx->root->childCount; i = xlsSemCallNext(ctx,i) ) {')
        source = source[:start] + call_body + source[end:]
    if current:
        # The audited root predicate matches the declaration kinds in the name
        # index. Class and inherited native members retain the original walk.
        start = source.index('static XL6_AstNode* xl6SemFindFunctionValueFunc(',
                             source.index(resolver))
        end = source.index('\nstatic ', start + 1)
        value_body = source[start:end]
        old = '        for ( i = 0; scope && i < scope->childCount; ++i ) {'
        if value_body.count(old) != 1:
            raise ValueError('shared function-value candidate loop changed; audit')
        # Keep the name observation at function entry, including rejected values.
        new = ('        for ( i = owner ? 0 : xlsSemCallFirstCandidate(ctx,name);\n'
               '              scope && i < scope->childCount;\n'
               '              i = owner ? i+1 : xlsSemCallNext(ctx,i) ) {')
        source = source[:start] + value_body.replace(old, new) + source[end:]
    for old, new in {
        '    xlsSemMemoBegin(&ctx);': '    xls_sem_call_scope callScope;\n    xlsSemCallsBegin(&callScope,&ctx);\n    xlsSemMemoBegin(&ctx);',
        '    xl6SemAnnotateTypeIdentities(&ctx, root);': '    xlsSemCallsEnd(&callScope);\n    xl6SemAnnotateTypeIdentities(&ctx, root);',
    }.items():
        if source.count(old) != 1:
            raise ValueError('shared call candidate lifetime seam changed; audit: ' + old)
        source = source.replace(old, new)
    # Signature mode is explicitly bound to this exact query. Ordinary checks
    # and completion queries keep the original expression/member paths.
    for old,new in {
        '    ctx.completionQuery = query;': '    ctx.completionQuery = query;\n    ctx.xlsSignature = xlsSignatureScopeCurrent(query)!=NULL;',
        'static int xl6SemCheckExprRaw(XL6_SemContext* ctx, XL6_AstNode* node)\n{': 'static int xl6SemCheckExprRaw(XL6_SemContext* ctx, XL6_AstNode* node)\n{\n    if(ctx->xlsSignature && node && node->kind==XL6_AST_CALL && xlsSemSignatureCaptureCall(ctx,node))return 0;',
        'static int xl6SemCaptureCompletion(XL6_SemContext* ctx,XL6_AstNode* node)\n{': '#include "analysis/frontend_sem_signature.inc"\n\nstatic int xl6SemCaptureCompletion(XL6_SemContext* ctx,XL6_AstNode* node)\n{',
    }.items():
        if source.count(old)!=1:raise ValueError('shared signature seam changed: '+old)
        source=source.replace(old,new)
    start=source.index('static void xl6SemCompletionMembers(')
    end=source.index('\n#include "analysis/frontend_sem_signature.inc"',start)
    members=source[start:end]
    for old,new in {
        ' XL6_CompletionQuery* q=ctx->completionQuery;': ' XL6_CompletionQuery* q=ctx->completionQuery;\n xls_signature_scope* signature=ctx->xlsSignature ? xlsSignatureScopeCurrent(q) : NULL;',
        '   name=field?member->text:xl6SemMemberName(member);if (!name) continue;': '   name=field?member->text:xl6SemMemberName(member);if (!name) continue;\n   if(signature && signature->targetName && strcmp(name,signature->targetName))continue;',
        '   xl6CompletionAdd(q,name,field?"field":"method",member->semanticSymbolId,selection,xl6SemCompletionType(ctx,type));xl6AstFree(type);': '   if(signature)xlsSemSignatureOffer(ctx,member,type,name);\n   else xl6CompletionAdd(q,name,field?"field":"method",member->semanticSymbolId,selection,xl6SemCompletionType(ctx,type));\n   xl6AstFree(type);',
    }.items():
        if members.count(old)!=1:raise ValueError('shared signature member seam changed: '+old)
        members=members.replace(old,new)
    source=source[:start]+members+source[end:]
    final_annotation_overlay = None
    if current:
        # Keep original native rules. Only direct MODULE child invocations may
        # consume an exact final-unit proof;all recursive native fallbacks and
        # the original C-owned validation remain present.
        first = source.index('static void xl6SemAnnotateTypeIdentities(')
        last = source.index('\ntypedef struct XL6_SemPlanLoopFrame', first)
        native_type = source[first:last]
        seam = '        xl6SemAnnotateTypeIdentities(ctx, node->children[i]);'
        if native_type.count(seam) != 1:
            raise ValueError('native final type child traversal changed; audit')
        hooked_type = native_type.replace(seam, '        if(node!=ctx->root || !xlsSemFinalTypeApply(ctx,i))\n' + seam)
        source = source[:first] + hooked_type + source[last:]
        first = source.index('static void xl6SemAnnotateExecutionPlans(')
        last = source.index('\nstatic int xl6SemCheckMainEntry(', first)
        native_plan = source[first:last]
        seam = '        xl6SemAnnotateExecutionPlans(ctx, node->children[i], &childState);'
        if native_plan.count(seam) != 1:
            raise ValueError('native final plan child traversal changed; audit')
        hooked_plan = native_plan.replace(seam,
            '        int xlsFinalRoot=ctx && node==ctx->root;\n'
            '        if(!xlsFinalRoot || !xlsSemFinalPlanBefore(ctx,i,&childState))\n' + seam + '\n'
            '        if(xlsFinalRoot)xlsSemFinalPlanAfter(ctx,i,&childState);')
        source = source[:first] + hooked_plan + source[last:]
        final_annotation_overlay = dict(originalTypeBodySha256=hashlib.sha256(native_type.encode()).hexdigest(),
            originalPlanBodySha256=hashlib.sha256(native_plan.encode()).hexdigest(),
            originalRulesPreserved=True,rootChildHooks=2,fullCOwnedValidation=True)
    # Final annotation rules stay in the audited TU. Extract
    # their original invocation block once so eager and deferred paths call
    # exactly the same helpers with the same plan-region initialization.
    start = source.index('    xl6SemAnnotateTypeIdentities(&ctx, root);')
    end = source.index('    xl6SemPopScope(&ctx, &globalScope);', start)
    tail = source[start:end]
    annotation = 'xl6SemAnnotateExecutionPlans(&ctx, root, &planState);' if current else 'xl6SemAnnotateExecutionPlans(root, &planState);'
    if tail.count(annotation) != 1:
        raise ValueError('shared final semantic annotation block changed; audit')
    source = source[:start] + '    xlsSemFinishAnnotations(&ctx, root);\n' + source[end:]
    seam = 'int xl6SemCheckModuleWithQuery('
    if source.count(seam) != 1:
        raise ValueError('shared deferred annotation include seam changed; audit')
    helper = (('#include "analysis/frontend_sem_final.inc"\n' if current else '') +
              'static void xlsSemFinalizeAnnotations(XL6_SemContext* ctx, XL6_AstNode* root)\n{\n' +
              ('    xlsSemFinalBegin(ctx,root);\n' if current else '') +
              tail.replace('&ctx', 'ctx') + '}\n#include "analysis/frontend_sem_tail.inc"\n\n')
    source = source.replace(seam, helper + seam)
    if current:
        seam='    if (!xl6SemValidateCOwnedTypes(&ctx,root,NULL)) ok=0;'
        if source.count(seam)!=1:
            raise ValueError('native C-owned validation boundary changed; audit')
        source=source.replace(seam,seam+'\n    int xlsNativeStatus=xlsSemPrepareNative(&ctx,root);\n'
            '    if(!xlsNativeStatus)ok=0;\n'
            '    else if(xlsNativeStatus>1 && !xl6SemValidateCOwnedTypes(&ctx,root,NULL))ok=0;')
    compiled = output / 'frontend/xl6_sem.c'
    effect_overlay = None
    if current:
        from native_semantic_effects_overlay import derive
        source,effect_overlay=derive(frontend,output,source)
    from native_type_constructor_overlay import derive as derive_type_constructor
    source,type_constructor=derive_type_constructor(frontend,output,source,current)
    source = semantic_cancellation(source, native_reuse=current)
    source = derive_type_sources(source)
    from native_aggregate_completion_overlay import derive as derive_aggregate_completion
    source,aggregate_completion=derive_aggregate_completion(source,frontend)
    from native_completion_errors_overlay import derive as derive_completion_errors
    source,completion_errors=derive_completion_errors(source)
    from native_assignment_completion_overlay import derive as derive_assignment_completion
    source,assignment_completion=derive_assignment_completion(source,frontend)
    from native_assignment_snapshot_overlay import derive as derive_assignment_snapshot
    source,assignment_snapshot=derive_assignment_snapshot(source,frontend)
    cursor_scalars=None
    if current:
        from native_cursor_scalar_overlay import derive as derive_cursor_scalars
        source,cursor_scalars=derive_cursor_scalars(source)
    literal_type='static const char* xl6SemLiteralExprTypeName(const XL6_AstNode* expr)\n{'
    if source.count(literal_type)!=1:
        raise ValueError('shared literal type helper changed; audit built-in constant completion')
    source += """
const char* xlsFrontendBuiltinLiteralType(XL6_AstKind kind)
{
    const XL6_AstNode literal={.kind=kind};
    return xl6SemLiteralExprTypeName(&literal);
}
"""
    compiled.write_text(source, encoding='utf-8', newline='\n')
    return original, compiled, dict(source=str(original), sourceSha256=hashlib.sha256(body).hexdigest(),
        compiledSource=str(compiled), compiledSha256=sha(compiled),
        change='bounded ordered conflict/completion and root-body call candidates,namespace/alias filters,original full-context and observed-declaration memos,independent immutable cursor/signature function-body views and lazy IR annotations;complete source/coordinate/symbol admission precedes views,original bodies/annotations materialize atomically on demand;ordinary/fresh eager unchanged',
        cancellation='cooperative module/function/statement/expression points; ordinary scope/type/call-index cleanup retained',
        nativeEarlyRetry=current,
        symbolAllocations='observe original allocator unchanged;source/range-proven function interval,immutable origin,current scalar/type-fact staging;predeclared IDs exact,foreign dynamic/type/nonfunction boundaries decline',
        auditedSeams=len(changes)+len(conflict_changes)+len(completion_changes)+16, memoBytes=64 * 1024 * 1024,
        deferredRegistryBytes=8 * 1024 * 1024,
        deferredBodyViewBytes=64 * 1024 * 1024,
        overloadCandidateBytes=8 * 1024 * 1024,
        syntheticTypeOrigins='eight explicit at-node constructors retain original AST source/ranges;original type rules unchanged',
        observedTypeQueries=type_queries, projectedAliasQueries=1 if current else 0,
        aggregateCompletion=aggregate_completion,
        importedBodyErrors=completion_errors,
        assignmentCompletion=assignment_completion,
        assignmentSnapshot=assignment_snapshot,
        cursorScalars=cursor_scalars,
        typeConstructor=type_constructor,
        currentUnitProbe=bool(current and _current_unit_probe), declarationEffects=effect_overlay,
        finalAnnotations=final_annotation_overlay,
        semanticCohort=C_INTEROP_COHORT if c_interop else UNIFIED_COHORT if unified else 'current-2084f8ac' if cohort_dependencies else None,
        auditedDependencies={**cohort_dependencies, str(registry): registry_sha, str(registry_header):registry_header_sha, str(ast): ast_sha})


def prepare_native_completion(frontend: Path, output: Path, namespaced: Path, *, _current_unit_probe=False) -> tuple[Path, Path, dict]:
    """Observe original emitter inputs without changing the filtered response."""
    original = frontend / 'src/sem/xl6_completion.c'
    digest = '384d4cf57a648900ee1b9d93df1895ba22526639f3393702891027c94053c94c'
    namespace_sha = 'de10164dcde8a4f4a0c3044012005850b64ea1d3c0d6d2570b3eecd9541cc658'
    c_interop=c_interop_selected(frontend)
    current_emitter=c_interop or sha(original)=='d56f80b8b3ca93e9ec4009a56ee9235a86b66674f2c2ea174a0f5db36fdef2bf'
    cohort_dependencies={}
    if current_emitter and not _current_unit_probe:
        from native_current_context_profile import profile
        cohort_dependencies=profile(frontend)
    if _current_unit_probe or current_emitter:
        from native_context_overlay import completion_source
        # Coherent parser/AST/XRT/emitter and current path matcher are checked
        # by the same standalone composer; its output must be byte-exact.
        _,verified,_=completion_source(frontend)
        if current_emitter:
            digest=final_active_pins(frontend)['src/sem/xl6_completion.c'] if c_interop else 'd56f80b8b3ca93e9ec4009a56ee9235a86b66674f2c2ea174a0f5db36fdef2bf'
            namespace_sha='5c7a7cd4c89938549d2a3da6a19621a7ba89ee875855def5b955c384da594bac'
        if hashlib.sha256(verified.encode('utf8')).hexdigest()!=namespace_sha:
            raise ValueError('completion namespace composition changed; audit')
    if sha(original) != digest:
        raise ValueError('shared completion emitter changed; audit prefix-only filtering, ordering, limits and canonical ownership')
    if sha(namespaced) != namespace_sha:
        raise ValueError('namespace completion adapter changed; audit complete projected labels before prefix observation')
    source = namespaced.read_text(encoding='utf-8').replace('\r\n', '\n')
    seam = ('static int xlsCompletionAddOriginal(XL6_CompletionQuery* q,const char* name,const char* kind,'
            'XL6_SymbolId symbolId,const XL6_AstNode* selection,char* canonical)')
    if source.count(seam) != 1:
        raise ValueError('shared completion emitter observation seam changed')
    start = source.index(seam)
    append = source.index(' length=strlen(name);bytes=', start)
    end = source.index('\n}\n', append) + 2
    declarations = ' XL6_CompletionItem *item,*items;size_t length,bytes,capacity;\n'
    guard = ' if (!name||!*name||!q||q->error) {xrtFree(canonical);return 0;}\n'
    private_filter = 'strchr(name,\'.\')||strncmp(name,"__xl6_",6)==0'
    prefix_filter = 'q->prefix&&strncmp(name,q->prefix,strlen(q->prefix))'
    original_prefix = (seam + '\n{\n' + declarations + guard +
        ' /* Resolver-private and qualified names require the import alias contract. */\n' +
        ' if (' + private_filter + '||(' + prefix_filter + ')) {xrtFree(canonical);return 1;}\n')
    if source[start:append] != original_prefix:
        raise ValueError('shared completion filtering/ownership body changed; audit before composing pool')
    # The appender's byte/item limits, growth, names and canonical ownership
    # remain the exact original body. Observe only names that pass its private
    # filter. Optional records copy text into an XRT buffer; the native prefix
    # filter's canonical buffers still become reusable immediately.
    original_append = source[append:end]
    appender = (seam.replace('xlsCompletionAddOriginal', 'xlsCompletionAppendNative') +
        '\n{\n' + declarations + original_append + '\n')
    # The optional collector has independent XRT buffer ownership. Keep every
    # original limit, growth step and item field. Strings use offsets until
    # final publication,with extra optional-budget checks. The filtered native
    # appender remains exact.
    if original_append.count('xrtStrDupN(name,length)') != 1 or original_append.count('xrtFree(canonical);') != 3:
        raise ValueError('completion appender ownership operations changed')
    pool_body = original_append.replace('XL6_CompletionItem', 'xls_completion_pool_record')
    pool_body = pool_body.replace('xrtStrDupN(name,length)', 'xlsCompletionPoolAppend(owner,name,length)')
    pool_body = pool_body.replace('xrtFree(canonical);', '(void)canonical;')
    pool_body = pool_body.replace('capacity=q->capacity?q->capacity*2:64;items=',
        'capacity=q->capacity?q->capacity*2:64;'
        'if(!xlsCompletionPoolRecordFits(owner,capacity)){q->error="completion pool budget exceeded";return 0;}items=')
    pool_body = pool_body.replace('item->canonical=canonical;',
        'item->canonical=canonical?xlsCompletionPoolAppend(owner,canonical,strlen(canonical)):0;'
        'if(canonical&&!item->canonical){q->error="cannot copy completion type";return 0;}')
    pool_appender = (seam.replace('xlsCompletionAddOriginal', 'xlsCompletionAppendPool')
        .replace('XL6_CompletionQuery* q,', 'xls_completion_pool_scope* owner,') +
        '\n{\n xls_completion_pool_build* q=&owner->build;\n' +
        declarations.replace('XL6_CompletionItem', 'xls_completion_pool_record') + pool_body + '\n')
    observe = 'xlsCompletionPoolObserve(q,name,kind,symbolId,selection,canonical,'
    filtered = (seam + '\n{\n' + guard +
        ' if (' + private_filter + ') {xrtFree(canonical);return 1;}\n' +
        ' if (' + prefix_filter + ') {' + observe + '1);return 1;}\n' +
        ' if (q->count>=XL6_COMPLETION_ITEMS && xlsCompletionOmitOverflow(q,name,canonical)) {xrtFree(canonical);return 1;}\n' +
        ' ' + observe + '0);\n' +
        ' return xlsCompletionAppendNative(q,name,kind,symbolId,selection,canonical);\n}\n')
    constants = """
int xlsFrontendCompletionAddBuiltinConstant(XL6_CompletionQuery* q,const char* name,char* canonical)
{
    return xlsCompletionAddOriginal(q,name,"constant",0,NULL,canonical);
}
"""
    source = source[:start] + '#include "analysis/frontend_completion_pool.inc"\n' + appender + pool_appender + filtered + constants + source[end:]
    compiled = output / 'native_completion/xl6_completion.c'
    compiled.parent.mkdir(parents=True, exist_ok=True)
    compiled.write_text(source, encoding='utf-8', newline='\n')
    return original, compiled, dict(source=str(original), sourceSha256=digest,
        compiledSource=str(compiled), compiledSha256=sha(compiled),
        composedFrom=str(namespaced), composedFromSha256=namespace_sha,
        auditedDependencies=cohort_dependencies,
        originalAppenderSha256=hashlib.sha256(original_append.encode('utf-8')).hexdigest(),
        poolAppenderSha256=hashlib.sha256(pool_body.encode('utf-8')).hexdigest(),
        change='original namespace/private filters and exact native appender;optional builder preserves original limits/growth/fields with XRT buffer offsets/final pointer publication and immediate original canonical recycling;existing context scope slot')


def prepare_stdlib_registry(frontend: Path, output: Path) -> dict | None:
    """Expose the XRT 2.1 declaration without changing the pinned parser or allocator."""
    relative = Path('src/stdlib/xl6_stdlib_data.c')
    original = frontend / relative
    header = original.with_suffix('.h')
    if sha(original) != '9a7e8f200425cbef50a02fd03b0437ff5c569d2b3e82d861619bc27a116c6b93':
        return None
    if sha(header) != '3c3136657b6ad7d209dadee2cd493c9ab113fa266af65421ddabeba7c73bba9d':
        raise ValueError('pinned stdlib registry header changed')
    ide = Path(__file__).resolve().parents[1]
    snapshot = ide / 'compiler-stdlib'
    repo = snapshot if snapshot.is_dir() else ide.parent
    registry = repo / relative
    generator = repo / 'tools/generate_stdlib_index.py'
    inputs = {str(p): sha(p) for p in (original, header, registry, generator)}
    entries = [line for line in registry.read_text(encoding='utf-8').splitlines()
               if line.lstrip().startswith('{"memory", "trim",')]
    if len(entries) != 1:
        raise ValueError('expected a single memory.trim declaration in the compiler registry')
    data = original.read_text(encoding='utf-8')
    anchor = '    {"memory", "stats",'
    if data.count(anchor) != 1:
        raise ValueError('pinned memory namespace changed')
    target = output / 'native_stdlib' / relative
    target.parent.mkdir(parents=True, exist_ok=True)
    current = registry.read_text(encoding='utf8')
    app = [row for row in current.splitlines() if row.lstrip().startswith('{"app", "')]
    if app:
        expected = {
            "resourceDir", "dataDir", "cacheDir", "configDir", "tempDir",
            "hasService", "openUri", "clipboardText", "setClipboardText",
            "pickFile", "hasPermission", "lifecycleState",
        }
        names = {row.split('"')[3] for row in app}
        if len(app) != len(expected) or names != expected:
            raise ValueError('Review the app module signature projection')
        start=current.index('static const char xl6StdAppresourceDirBody')
        bodies=current[start:current.index('static const char xl6StdPathAppDirBody',start)]
        data=data.replace('const XL6_StdlibFunc xl6StdlibFuncs[] = {', bodies+'const XL6_StdlibFunc xl6StdlibFuncs[] = {')
    target.write_text(data.replace(anchor, '\n'.join(entries+app)+'\n'+anchor), encoding='utf-8', newline='\n')
    declarations = re.sub(r'(?m)^(#define XL6_STDLIB_FUNC_COUNT )(\d+)$',
                          lambda m: m[1] + str(int(m[2]) + 1 + len(app)), header.read_text(encoding='utf-8'))
    target.with_suffix('.h').write_text(declarations, encoding='utf-8', newline='\n')
    subprocess.run([sys.executable, '-B', str(generator), '--root', str(output / 'native_stdlib')],
                   check=True, stdout=subprocess.DEVNULL)
    return dict(source=str(original), sourceSha256=inputs[str(original)],
                compiledSource=str(target), compiledSha256=sha(target),
                auditedDependencies=inputs, change='Project memory.trim and application services from the compiler registry')


def prepare_native_stdlib(frontend: Path, output: Path) -> tuple[Path, Path, dict]:
    """Adapt spelling filters and query-only namespace discovery around the shared rules."""
    original = frontend / 'src/stdlib/xl6_stdlib.c'
    body = original.read_bytes()
    digest=hashlib.sha256(body).hexdigest()
    current=c_interop_selected(frontend) or digest=='e45f88b2e1dba9bad5cf4caab928eccf6d04cf0dcc9c7b694141609cc7e0ef10'
    audited={}
    if current:
        from native_current_stdlib_profile import profile
        audited=profile(frontend)
    elif digest != 'bf863afd1bdef637388e6e4198813484f90e4eb8f1399580d75304e70a110919':
        raise ValueError('shared stdlib changed; audit scope producers/name lifetimes/free paths and exact-text discovery predicates')
    source = verify_domains(body.decode('utf-8').replace('\r\n', '\n'),frontend=frontend,current=current)
    changes = {
        '#include <stdio.h>': '#include <stdio.h>\n#include "analysis/frontend_stdlib.inc"',
        'static void xl6StdlibRewriteMemberToLiteral(':
            '#include "analysis/frontend_stdlib_namespace.inc"\n\nstatic void xl6StdlibRewriteMemberToLiteral(',
        '                 !xl6StdlibIsCompilerIntrinsicMember(ns, node->text) ) {':
            '                 !xl6StdlibIsCompilerIntrinsicMember(ns, node->text) ) {\n'
            '                if (xlsStdlibNamespaceCursor(node)) return xlsStdlibCaptureNamespace(node,ns,used);',
        '    size_t capacity;\n} XL6_StdlibNameScope;':
            '    size_t capacity;\n    struct xls_stdlib_scope_index* xlsIndex;\n    int xlsIndexDisabled;\n} XL6_StdlibNameScope;\n#include "analysis/frontend_stdlib_scope.inc"',
        'static void xl6StdlibScopeFree(XL6_StdlibNameScope* scope)\n{':
            'static void xlsStdlibScopeFreeOriginal(XL6_StdlibNameScope* scope)\n{',
        'static int xl6StdlibScopeContains(const XL6_StdlibNameScope* scope, const char* name)\n{':
            'static int xlsStdlibScopeContainsOriginal(const XL6_StdlibNameScope* scope, const char* name)\n{',
        'static int xl6StdlibScopeAdd(XL6_StdlibNameScope* scope, const char* name)\n{':
            'static int xlsStdlibScopeAddOriginal(XL6_StdlibNameScope* scope, const char* name)\n{',
        'static int xl6StdlibNodeUsesTypeName(const XL6_AstNode* node, const char* typeName)\n{':
            'static int xlsStdlibTypeOriginal(const XL6_AstNode* node, const char* typeName)\n{',
        'static int xl6StdlibNodeUsesMemberName(const XL6_AstNode* node, const char* memberName)\n{':
            'static int xlsStdlibMemberOriginal(const XL6_AstNode* node, const char* memberName)\n{',
        'int xl6StdlibExpandModule(XL6_AstNode* root, XL6_DiagList* diags)\n{':
            'static int xlsStdlibExpandOriginal(XL6_AstNode* root, XL6_DiagList* diags)\n{',
        '    xl6StdlibApplyDeps(used);\n    needsCoreClass =':
            '    xl6StdlibApplyDeps(used);\n    xlsStdlibScanBegin(root);\n    needsCoreClass =',
        '    ok = builder.ok && xl6StdlibMergeGeneratedDecls(root, builder.data, diags);':
            '    xlsStdlibScanEnd();\n    ok = builder.ok && xl6StdlibMergeGeneratedDecls(root, builder.data, diags);',
    }
    if current:
        # Preserve the compiler's actual concurrent-library visibility even
        # when a member marker hides the spelling which would load its helpers.
        channel = '        if(needsChannelDirect)xl6StdlibBuilderAppend(&builder,xl6StdlibChannelDirectFutureSource);'
        if channel in source:
            changes[channel] = ('        if(xlsActiveStdlibScan && xlsActiveStdlibScan->completion) '
                                'xlsFrontendEnableChannelLibrary();\n' + channel)
        changes.pop('    xl6StdlibApplyDeps(used);\n    needsCoreClass =')
        changes['    xl6StdlibApplyDeps(used);\n    /* Resolve the whole declaration island']='    xl6StdlibApplyDeps(used);\n    xlsStdlibScanBegin(root);\n    /* Resolve the whole declaration island'
    for old, new in changes.items():
        if source.count(old) != 1:
            raise ValueError('shared stdlib scan seam changed; audit: ' + old)
        source = source.replace(old, new)
    source=derive_raw_stdlib(source)
    compiled = output / 'frontend/xl6_stdlib.c'
    compiled.write_text(source, encoding='utf-8', newline='\n')
    return original, compiled, dict(source=str(original), sourceSha256=hashlib.sha256(body).hexdigest(),
        compiledSource=str(compiled), compiledSha256=sha(compiled), auditedSeams=len(changes),
        auditedDependencies=audited,stdlibCohort='current-2084f8ac' if current else 'legacy',
        change='bounded scope spelling filters and cursor-only namespace projection using native function declarations',
        indexBytes=8 * 1024 * 1024)


def dependencies(body: str) -> list[Path]:
    """Read a GCC -MM rule with a fixed, drive-independent -MT target."""
    body = body.replace("\r\n", "\n").replace("\\\n", "").split(":", 1)[1]
    words, current, at = [], [], 0
    while at < len(body):
        char = body[at]
        if char == "\\" and at + 1 < len(body) and body[at + 1] in " \t\\#:":
            at += 1
            current.append(body[at])
        elif char.isspace():
            if current:
                words.append("".join(current))
                current = []
        else:
            current.append(char)
        at += 1
    if current:
        words.append("".join(current))
    return [Path(word).resolve() for word in words]


def prepare_native_types(frontend: Path, output: Path) -> tuple[Path, Path, dict]:
    from native_index_overlay import types
    return types(frontend, output)


def prepare_native_parser(frontend: Path, output: Path) -> tuple[Path, Path, dict]:
    from native_signature_overlay import parser
    return parser(frontend, output)


def prepare_native_lexer(frontend: Path, output: Path) -> tuple[Path, Path, dict]:
    from native_signature_overlay import lexer
    return lexer(frontend, output)


def prepare_native_ast(frontend: Path, output: Path) -> tuple[Path, Path, dict]:
    from native_ast_overlay import derive
    return derive(frontend, output)


def prepare_current_loader_oracles(frontend: Path, output: Path):
    """Namespace independent unmodified loader/report/package reference units."""
    if sha(frontend/'src/compile/xl6_source_overlay.c')!='7e2e3c2335dd8e785d4f6205ee677272777c20472f9c36458c5b618cccde52c9' and not c_interop_selected(frontend):return [],None
    import re
    from native_current_context_profile import profile
    profile(frontend)
    headers=['src/compile/xl6_source_report.h','src/compile/xl6_source_overlay.h','src/compile/xl6_imports.h','src/package/xl6_package.h','src/package/xl6_compiled_package.h']
    declarations='\n'.join((frontend/p).read_text(encoding='utf8') for p in headers)
    names=sorted(set(re.findall(
        r'\b(xl6(?:SourceReport|SourceOverlay|ImportDeps|Imports|Package|CompiledPackage|CompiledNativeFeatures)\w*)\s*\(',
        declarations)))
    folder=output/'loader_oracles';folder.mkdir()
    aliases=folder/'loader_oracle_names.h';aliases.write_text(''.join('#define '+n+' xlsReference'+n.removeprefix('xl6')+'\n' for n in names),encoding='utf8',newline='\n')
    sources=[]
    for rel in ['src/compile/xl6_source_report.c','src/compile/xl6_source_overlay.c','src/compile/xl6_imports.c','src/package/xl6_package.c']:
        source=folder/('reference_'+Path(rel).name);source.write_bytes((frontend/rel).read_bytes());sources.append(source)
    return sources,aliases


def prepare_reference_owner_fixture(ide: Path, output: Path) -> tuple[Path, Path, list[dict]]:
    """Private phase fences and one constructor substitution; normal host unchanged."""
    source = ide / 'src/services/project_references.c'
    snapshot = ide / 'src/services/language_snapshot.c'
    body = source.read_text('utf8')
    definition = 'static int locations(xarray* rows,reference_output* out)'
    marker = 'static xtaskoutcome execute('
    if body.count(definition) != 1 or body.count(marker) != 1:
        raise ValueError('reference owner publication fixture seam changed')
    folder = output / 'owner_fixtures'
    folder.mkdir()
    coordinator = folder / 'project_references.c'
    body = body.replace(definition, 'static int ownerLocationsOriginal(xarray* rows,reference_output* out)')
    body = body.replace(marker, 'static int locations(xarray* rows,reference_output* out){int okay=ownerLocationsOriginal(rows,out);if(okay)ownerFence(6);return okay;}\n' + marker)
    coordinator.write_text(body, encoding='utf8', newline='\n')
    alternate = folder / 'owner_snapshot_fault.c'
    alternate.write_text('#define xideSemanticReferenceShardCreate ownerFaultShardCreate\n#include "services/language_snapshot.c"\n', encoding='utf8', newline='\n')
    return coordinator, alternate, [
        dict(source=str(source), sourceSha256=sha(source), compiledSource=str(coordinator),
             compiledSha256=sha(coordinator), fixtureOnly=True,
             change='original Location serializer body; fixture-only post-serialization publication fence'),
        dict(source=str(snapshot), sourceSha256=sha(snapshot), compiledSource=str(alternate),
             compiledSha256=sha(alternate), fixtureOnly=True,
             change='include original snapshot body with one fixture-only shard constructor substitution')]


def native_test_arguments(name: str, output: Path) -> list[str]:
    """Create private fixture inputs for either inline or deferred execution."""
    faults = ("workspace_edit_journal_fault_test", "workspace_edit_spool_fault_test",
              "workspace_edit_write_fault_test")
    if name not in (
        "model_decode_batch_test", "workspace_discovery_test", "workspace_discovery_publish_test",
        "workspace_symbol_frame_test", "workspace_reference_frame_test", "file_watch_test",
        "file_watch_lease_test", "workspace_edit_journal_test", "workspace_edit_write_test",
        "workspace_edit_file_export_test", "workspace_edit_spool_test", "workspace_edit_spool_guard_test",
        *faults,
    ):
        return []
    directory = output / (name + "-fixtures")
    directory.mkdir()
    if name == "model_decode_batch_test":
        return [str(directory), str(output / (name + "-report.json"))]
    return [str(directory), "0"] if name in faults else [str(directory)]


def native_test_timeout(name: str) -> int:
    if name == "analysis_ir_persistent_fault_test":
        return 180
    # Native borrow exercises over a million parity assertions in one process.
    # These timeouts bound whole fixtures, not individual request latency.
    if name in ("analysis_ir_scan_test", "analysis_index_canonical_test", "analysis_native_borrow_test",
                "workspace_edit_spool_guard_test"):
        return 120
    return 30


def native_test_passed(stdout: bytes) -> bool:
    return b"passed:" in stdout or bool(re.search(rb"(?m)^PASS\b", stdout))


def main() -> None:
    ide = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    frontend_options = parser.add_mutually_exclusive_group()
    frontend_options.add_argument("--frontend-root", type=Path, default=ide.parent)
    frontend_options.add_argument("--pinned-frontend", action="store_true",
                                  help="restore the audited frontend and SDK from local Git history")
    parser.add_argument("--output", type=Path, required=True, help="fresh build directory")
    parser.add_argument("--cc", default=shutil.which("gcc") or "E:/software/w64devkit/bin/gcc.exe")
    parser.add_argument("--server", action="store_true", help="also build the external language-server host")
    parser.add_argument("--skip-tests", action="store_true", help="build only, without compiling or running core fixtures")
    parser.add_argument("--build-only", action="store_true", help="compile/link fixtures without executing them; permits paired validation in the root runtime")
    parser.add_argument("--jobs", type=int, default=1, help="independent compiler jobs (1..8; default1)")
    parser.add_argument('--compile-timeout', type=int, default=180,
                        help='seconds allowed for each compile unit (default: 180)')
    parser.add_argument("--configuration", choices=("Debug", "Release"), default="Release")
    parser.add_argument("--cflag", action="append", default=[],
                        help="additional compiler option; repeat --cflag=-option as needed")
    parser.add_argument('--typed-coordinate-certificate', action='store_true',
                        help='reuse verification after coordinate-only edits with the audited Windows or Linux x64 Release verifier')
    args = parser.parse_args()
    if not 1<=args.jobs<=8:parser.error('--jobs must be in1..8')
    if args.compile_timeout <= 0:
        parser.error('--compile-timeout must be positive')
    coordinate_linux = sys.platform == 'linux' and os.uname().machine == 'x86_64'
    if args.typed_coordinate_certificate and (not (os.name == 'nt' or coordinate_linux) or
                                              args.configuration != 'Release' or args.cflag):
        parser.error('--typed-coordinate-certificate requires standard Windows or Linux x64 Release compiler flags')
    if args.server and os.name != "nt" and not sys.platform.startswith("linux"):
        parser.error("the standalone language-server host supports Windows and Linux")
    windows_host_tests = args.server and os.name == "nt"
    tests = CORE_TESTS + (HOST_TESTS if windows_host_tests else ())
    tests=(*tests,'analysis_ir_projection_test')
    frontend, output = args.frontend_root.resolve(), args.output.resolve()
    cc = Path(args.cc).resolve()
    if not cc.is_file():
        parser.error(f"C compiler does not exist: {cc}")
    if args.typed_coordinate_certificate and coordinate_linux:
        try:
            target = subprocess.run([str(cc), '-dumpmachine'], check=True, capture_output=True,
                                    text=True, timeout=10).stdout.strip().split('-')
        except (OSError, subprocess.SubprocessError) as error:
            parser.error(f'cannot identify the Linux coordinate verifier compiler target: {error}')
        if target[0] != 'x86_64' or 'linux' not in target:
            parser.error('--typed-coordinate-certificate requires an x86_64 Linux compiler target')
    output.mkdir(parents=True, exist_ok=False)
    try:
        if args.pinned_frontend:
            from native_pinned_frontend import prepare as prepare_pinned
            frontend,frontend_materials=prepare_pinned(ide.parent,output/'frontend-inputs')
        else:
            frontend,frontend_materials=prepare_frontend_inputs(frontend,output/'frontend-inputs')
    except ValueError as error:
        parser.error(str(error))
    c_interop = c_interop_selected(frontend)
    from native_final_c_interop_profile import CLEANUP_SCAN_REVISION, CURRENCY_REVISION, XGE_REVISION, XGE_CALLBACK_REVISION
    projection_revisions = ('current-projection-20261111','current-ownership-20261116',
                            XGE_REVISION,XGE_CALLBACK_REVISION,CLEANUP_SCAN_REVISION,CURRENCY_REVISION)
    current_core = frontend_materials.get('sourceRevision') in ('current-core-20261108', *projection_revisions)
    if current_core and not args.skip_tests:tests=('analysis_native_selection_test','analysis_current_core_test',*tests)
    unified = c_interop or ((frontend/'src/sem/xl6_sem.c').is_file() and sha(frontend/'src/sem/xl6_sem.c')==UNIFIED_PINS['src/sem/xl6_sem.c'])
    if completion_facts(frontend) and not args.skip_tests:tests=('analysis_completion_visibility_test',*tests)
    if unified and not args.skip_tests:tests=('analysis_unified_semantic_test',*tests)
    sources = [(frontend / source, False) for source in FRONTEND_SOURCES]
    sources += [(ide / "src/analysis/runtime.c", False)]
    sources += [(ide / "src/protocol/input_state.c", True)]
    sources += [(ide / "src/protocol/diagnostic_paths.c", True)]
    sources += [(ide / "src/analysis/semantic_tokens.c", True)]
    sources += [(ide / path, True) for path in (
    "src/analysis/frontend_cancel.c", "src/analysis/frontend_ir_regions.c", "src/analysis/frontend_symbols.c", "src/analysis/text.c", "src/analysis/context.c", "src/analysis/frontend_context.c", "src/analysis/frontend_raw_body.c", "src/analysis/frontend_entry_cache.c", "src/analysis/module_store.c", "src/analysis/entity_store.c", "src/analysis/module_graph.c", "src/analysis/input_view.c", "src/analysis/input_topology.c", "src/analysis/dependency_graph.c", "src/analysis/ast_size.c", "src/analysis/ast_storage.c", "src/analysis/ast_materialize.c", "src/analysis/ast_clone.c", "src/analysis/ast_intern.c", "src/analysis/function_unit.c", "src/analysis/typed_module.c", "src/analysis/syntax.c", "src/analysis/session.c", "src/analysis/worker.c", "src/analysis/projection.c", "src/analysis/folding.c", "src/analysis/selection.c", "src/analysis/semantic.c", "src/analysis/signature.c", "src/analysis/signature_session.c", "src/analysis/check.c", "src/analysis/dispatch.c", "src/analysis/callable.c", "src/analysis/input_batch.c", "src/analysis/frontend_overlay.c", "src/analysis/check_session.c", "src/analysis/dependency_session.c", "src/analysis/completion_session.c",
    )]
    sources += [(ide / "src/analysis/formatting.c", True)]
    sources += [(ide / "src/analysis/frozen_inputs.c", True)]
    sources += [(ide / "src/analysis/report_index.c", True)]
    sources += [(ide / "src/analysis/ir_node_graph.c", True)]
    sources += [(ide / "src/analysis/ir_table_graph.c", True)]
    sources += [(ide / "src/analysis/ir_node_link.c", True)]
    sources += [(ide / "src/analysis/ir_type_link.c", True)]
    sources += [(ide / "src/analysis/ir_call_link.c", True), (ide / "src/analysis/ir_record_link.c", True), (ide / "src/analysis/ir_control_link.c", True), (ide / "src/analysis/ir_enum_link.c", True)]
    if not args.skip_tests:
        sources += [(ide / "src/protocol/document_sync.c", True)]
        # These private fixtures include the exact generated native TUs; use
        # their native warning profile. Their objects never enter core/server.
        sources += [(ide / "tests" / (name + ".c"), name not in
                     ("analysis_semantic_read_front_test", "analysis_ir_sparse_decode_test", "analysis_ir_projection_test", "analysis_ir_capacity_test",
                      "analysis_semantic_final_input_test", "analysis_ir_input_test", "analysis_ir_call_cache_contract_test", "analysis_ir_name_cache_contract_test", "analysis_ir_handle_group_contract_test", "analysis_ir_pipeline_nodes_test", "analysis_ir_pipeline_contract_test", "analysis_ir_function_exit_contract_test", "analysis_final_environment_test", "analysis_index_canonical_guards_test",
                      "analysis_semantic_alias_reads_test", "analysis_type_constructor_test", "analysis_ir_derived_test", "analysis_ir_parameters_test", "analysis_ir_classifier_test", "analysis_model_source_test", "analysis_ir_topology_test")) for name in tests]
    if args.server:
        sources += [(ide / path, True) for path in SERVER_SOURCES]
    if windows_host_tests:
        sources += [(ide / path, True) for path in CLIENT_TEST_SOURCES]
    if any(not path.is_file() for path, _ in sources):
        parser.error("frontend root must contain the shared xlang lexer, parser, AST and XRT assets")
    unified_materials={}
    if unified and not args.skip_tests:
        folder=output/'unified-fixtures';folder.mkdir()
        entries=[]
        corpus=[(ide.parent/'test/cases'/(name+'.xl'),name,accepted) for name,accepted in UNIFIED_CORPUS]
        if c_interop:
            corpus += [(ide.parent/'test/cases'/(name+'.xl'),name,accepted) for name,accepted in C_INTEROP_CORPUS]
            corpus += [(ide.parent/'test/cases'/(name+'.xl'),name,accepted) for name,accepted in async_corpus(frontend)]
            if async_corpus(frontend):corpus += [(ide/'tests/fixtures/async-results'/(name+'.xl'),name,accepted) for name,accepted in ASYNC_RESULT_PRIVATE_CORPUS]
            corpus += [(ide/'tests/fixtures/c-interop'/(name+'.xl'),'bad_c_interop_'+name,0) for name in C_INTEROP_NEGATIVE]
        for original,name,accepted in corpus:
            target=folder/(name+'.xl')
            target.write_bytes(original.read_bytes())
            unified_materials[str(original)]=sha(original);unified_materials[str(target)]=sha(target)
            entries.append('{"'+name+'",'+str(accepted)+'},')
        header=folder/'unified_semantic_cases.inc';header.write_text('\n'.join(entries)+'\n',encoding='utf8',newline='\n')
        unified_materials[str(header)]=sha(header)
    loader_references,loader_aliases=(prepare_current_loader_oracles(frontend,output) if not args.skip_tests else ([],None))
    sources += [(p,False) for p in loader_references]
    # Keep the pinned compiler assets immutable. This checked build overlay
    # makes the existing private serializer budget configurable; no grammar,
    # fact collection or index algorithm is duplicated in the IDE.
    try:
        owner_coordinator, owner_snapshot, owner_overlays = (prepare_reference_owner_fixture(ide, output)
            if windows_host_tests and not args.skip_tests else (None, None, []))
        original_index, generated_index, index_overlay = prepare_native_index(frontend, output)
        original_ir, generated_ir, ir_overlay = prepare_native_ir(frontend, output)
        original_sem, generated_sem, sem_overlay = prepare_native_sem(frontend, output)
        for field_name,field_source,field_derive,field_metadata in (
            ('semantic',generated_sem,derive_field_semantic,sem_overlay),
            ('index',generated_index,derive_field_index,index_overlay),
            ('ir',generated_ir,derive_field_ir,ir_overlay)):
            field_path=output/'native_fields'/field_source.name
            field_metadata['fieldBindings']=field_derive(field_source,field_path)
            if field_name=='semantic':generated_sem=field_path
            elif field_name=='index':generated_index=field_path
            else:generated_ir=field_path
        callable_path=output/'native_callables/xls_native_callables.c'
        sem_overlay['callableRelations']=derive_callable(generated_sem,callable_path)
        sources.append((callable_path,True))
        original_stdlib, generated_stdlib, stdlib_overlay = prepare_native_stdlib(frontend, output)
        registry_overlay = prepare_stdlib_registry(frontend, output)
        original_types, generated_types, types_overlay = prepare_native_types(frontend, output)
        original_ast, generated_ast, ast_overlay = prepare_native_ast(frontend, output)
        original_parser, generated_parser, parser_overlay = prepare_native_parser(frontend, output)
        original_lexer, generated_lexer, lexer_overlay = prepare_native_lexer(frontend, output)
        identifier_source = output / 'native_identifier' / generated_lexer.name
        lexer_overlay['identifier'] = derive_identifier(generated_lexer, identifier_source)
        generated_lexer = identifier_source
        original_stack, generated_stack, stack_overlay = derive_parser_ownership(frontend, output)
        qualified_stack=output/'native_qualified_types'/generated_stack.name
        stack_overlay['qualifiedTypeRanges']=derive_qualified_type_ranges(generated_stack,frontend/'src/parser/xl6_parser.y',qualified_stack)
        generated_stack=qualified_stack
        context_overlays = derive_context_runtime(frontend, output)
        namespaced_completion = next(Path(row['compiledSource']) for row in context_overlays
                                     if Path(row['source']).name == 'xl6_completion.c')
        original_completion, generated_completion, completion_overlay = prepare_native_completion(frontend, output, namespaced_completion)
        runtime_overlay = derive_process_runtime(frontend / 'lib/xrt/xrt.h', output / 'native_xrt/xrt.h')
        span_runtime = derive_span_runtime(Path(runtime_overlay['compiledSource']),
                                          output / 'native_runtime/xrt-span-impl.h') if (
                                              args.server and os.name == 'nt' and args.configuration == 'Release') else None
    except ValueError as error:
        parser.error(str(error))
    coordinate_inputs = {}
    if args.typed_coordinate_certificate:
        for relative, expected in TYPED_COORDINATE_VERIFIER.items():
            path = output / relative
            if not path.is_file() or sha(path) != expected:
                parser.error('typed coordinate verifier input changed: ' + relative)
            coordinate_inputs[str(path)] = expected
    if not args.skip_tests and ir_overlay.get('irDependencyCohort') in ('current-ed78373d',UNIFIED_COHORT,C_INTEROP_COHORT,FINAL_COHORT):
        # Original backend builds populated targets for the provider verifier
        # fixture only; the analysis service still uses its existing raw IR.
        sources.append((frontend/'src/ir/xl6_ir_lower.c',False))
    raw_owner_fixture=None
    if not args.skip_tests:
        raw_owner_fixture=output/'frontend/syntax_raw_fixture.c'
        raw_owner_fixture.write_text('#define XLS_RAW_BODY_VERIFY_OWNERS 1\n#include "'+(ide/'src/analysis/syntax.c').as_posix()+'"\n',encoding='utf8',newline='\n')
        sources.append((raw_owner_fixture,True))
    if owner_snapshot:
        sources.append((owner_snapshot, True))
    sources = [(generated_index if path == original_index else path, owned) for path, owned in sources]
    sources = [(generated_ir if path == original_ir else path, owned) for path, owned in sources]
    sources = [(generated_sem if path == original_sem else path, owned) for path, owned in sources]
    sources = [(generated_completion if path == original_completion else path, owned) for path, owned in sources]
    sources = [(generated_stdlib if path == original_stdlib else path, owned) for path, owned in sources]
    if registry_overlay:
        sources = [(Path(registry_overlay['compiledSource']) if str(path) == registry_overlay['source'] else path, owned)
                   for path, owned in sources]
    sources = [(generated_types if path == original_types else path, owned) for path, owned in sources]
    sources = [(generated_ast if path == original_ast else path, owned) for path, owned in sources]
    sources = [(generated_parser if path == original_parser else path, owned) for path, owned in sources]
    sources = [(generated_lexer if path == original_lexer else path, owned) for path, owned in sources]
    sources = [(generated_stack if path == original_stack else path, owned) for path, owned in sources]
    scoped_sources = {Path(row['source']): Path(row['compiledSource']) for row in context_overlays}
    sources = [(scoped_sources.get(path, path), owned) for path, owned in sources]
    # The historical grammar, scanner and XRT remain an audited set. Stage
    # just the shared preprocessor and lexer API before dependency discovery.
    pp = output / 'pp'
    engine = ide.parent
    generator = engine / 'tools/generate_product_version.py'
    pp_inputs = {str(f): sha(f) for f in (generator, ide / 'data/version.json')}
    subprocess.run([sys.executable, str(generator), str(pp / 'include/xl_version.h')], check=True)
    for item in [engine / 'src/lexer/xl6_lexer_api.h', engine / 'src/lexer/xl6_lexer_api.c',
                 engine / 'src/common/xl6_compiler_tls.h', *sorted((engine / 'src/preprocess').glob('xl6_*'))]:
        target = pp / item.relative_to(engine)
        target.parent.mkdir(parents=True, exist_ok=True)
        pp_inputs[str(item)] = sha(item)
        target.write_bytes(item.read_bytes())
        if sha(target) != pp_inputs[str(item)]:
            raise ValueError('preprocessor input changed: ' + str(item))
    sources = [(pp / 'src/lexer/xl6_lexer_api.c' if path == frontend / 'src/lexer/xl6_lexer_api.c'
                else path, owned) for path, owned in sources]
    if registry_overlay and (engine / 'src/backend/xl6_target_abi.h').exists():
        from target_frontend import targets
        sources = targets(engine, frontend, output, sources, pp_inputs)
    env = dict(os.environ)
    env["PATH"] = str(cc.parent) + os.pathsep + env.get("PATH", "")
    common = ["-std=c11", "-ffunction-sections", "-fdata-sections", "-DXRT_MODULE_ALL=", "-DXLS_COMPILER_XRT=1",
              "-finput-charset=UTF-8", "-fexec-charset=UTF-8",
              "-I" + str(ide / "src"), "-I" + str(pp), "-I" + str(output / "native_fields"),
              "-I" + str(output / "native_qualified_types"), "-I" + str(output / "native_identifier"),
              "-I" + str(output / "frontend"), "-I" + str(frontend),
              "-I" + str(frontend / "src/ir"),
              "-I" + str(frontend / "release"), "-I" + str(frontend / "release/include"),
              "-I" + str(output / 'native_xrt'), "-I" + str(frontend / "lib/xrt"),
              "-include", str(output / 'native_xrt/xrt.h')]
    if registry_overlay:
        common.insert(common.index('-I' + str(frontend)), '-I' + str(output / 'native_stdlib'))
    # MODULE_ALL also selects memory-debug pointer validation. Its release
    # path scans heap ownership when freeing large JSON trees. Select the
    # library's existing release policy consistently in EVERY translation unit;
    # Debug keeps the diagnostic allocator. This does not change analysis or
    # source/provenance validation and does not touch the XGE-owned GUI runtime.
    common += ["-O2", "-DXRT_EXCLUDE_MEMORY_DEBUG="] if args.configuration == "Release" else ["-O0", "-g"]
    # Set the supported Windows API floor before the forced XRT/CRT headers.
    # Otherwise MinGW selects its newer default before Win7 adapters can
    # declare their target, mixing configurations or failing strict fixtures.
    if os.name == "nt":common += ["-D_WIN32_WINNT=0x0601", "-DWINVER=0x0601"]
    if ir_overlay.get('irDependencyCohort') in ('current-ed78373d',UNIFIED_COHORT,C_INTEROP_COHORT,FINAL_COHORT):common+=['-DXLS_NATIVE_IR_PROVIDER_FIELDS=1']
    if ir_overlay.get('irDependencyCohort') in (C_INTEROP_COHORT,FINAL_COHORT):common+=['-DXLS_NATIVE_IR_FOREIGN_FIELDS=1']
    if async_corpus(frontend):common+=['-DXLS_NATIVE_ASYNC_RESULTS=1']
    if frontend_materials.get('cohort')==FINAL_COHORT:common+=['-DXLS_NATIVE_FINAL_INTEROP=1']
    if current_core:common+=['-DXLS_NATIVE_CURRENT_CORE=1']
    index_budget_flag = "-DXL6_INDEX_BYTES=" + str(NATIVE_INDEX_BYTES) + "u"
    common += [index_budget_flag]
    common += args.cflag
    if coordinate_inputs:
        common += ['-DXLS_IR_TYPED_COORDINATE_CERTIFICATE=1']
    if current_core and sha(generated_ir) == TYPED_OPERAND_VERIFIER:
        common += ['-DXLS_IR_TYPED_OPERAND_CERTIFICATE=1']
    strict = ["-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter"]
    shared = ["-Wall", "-Wno-pointer-sign", "-Wno-unused-function", "-Wno-unused-variable",
              "-Wno-unused-but-set-variable", "-Wno-format-truncation", "-Wno-dangling-pointer"]
    libraries = ["-lm"]
    if os.name == "nt":
        libraries += ["-lws2_32", "-lwinhttp", "-liphlpapi", "-lgdi32", "-luser32", "-lshell32",
                      "-lole32", "-lwinmm", "-lavrt", "-lversion", "-lbcrypt", "-ladvapi32"]
    else:
        common += ["-D_GNU_SOURCE=1"]
        libraries += ["-pthread", "-ldl"]
    commands, inputs, outputs, runs, imports = [], {str(Path(__file__).resolve()): sha(Path(__file__)),
        str(original_index): index_overlay["sourceSha256"], str(original_ir): ir_overlay["sourceSha256"],
        str(original_sem): sem_overlay["sourceSha256"], str(original_stdlib): stdlib_overlay["sourceSha256"],
        str(original_completion): completion_overlay["sourceSha256"],
        str(original_types): types_overlay["sourceSha256"]}, {}, [], {}
    source_overlays = [index_overlay, ir_overlay, sem_overlay, completion_overlay, stdlib_overlay, types_overlay, ast_overlay, parser_overlay, lexer_overlay, stack_overlay, *context_overlays, *owner_overlays]
    inputs.update(pp_inputs)
    inputs.update(unified_materials)
    inputs.update(frontend_materials['originalInputs'])
    inputs.update(coordinate_inputs)
    inputs.update({row['source']: row['sourceSha256'] for row in owner_overlays})
    inputs[str(Path(__file__).with_name('native_cancellation_overlay.py').resolve())] = sha(Path(__file__).with_name('native_cancellation_overlay.py'))
    inputs[str(Path(__file__).with_name('native_ir_memo_overlay.py').resolve())] = sha(Path(__file__).with_name('native_ir_memo_overlay.py'))
    inputs[str(Path(__file__).with_name('native_ir_scan_overlay.py').resolve())] = sha(Path(__file__).with_name('native_ir_scan_overlay.py'))
    inputs[str(Path(__file__).with_name('native_current_ir_overlay.py').resolve())] = sha(Path(__file__).with_name('native_current_ir_overlay.py'))
    inputs[str(Path(__file__).with_name('native_ir_derived_overlay.py').resolve())] = sha(Path(__file__).with_name('native_ir_derived_overlay.py'))
    inputs[str(Path(__file__).with_name('native_ir_exit_profile.py').resolve())] = sha(Path(__file__).with_name('native_ir_exit_profile.py'))
    inputs[str(Path(__file__).with_name('native_current_ir_profile.py').resolve())] = sha(Path(__file__).with_name('native_current_ir_profile.py'))
    inputs[str(Path(__file__).with_name('native_current_retirement_profile.py').resolve())] = sha(Path(__file__).with_name('native_current_retirement_profile.py'))
    for name in ('native_frontend_inputs.py','native_c_interop_profile.py','native_current_unified_profile.py','native_current_semantic_profile.py','native_semantic_effects_overlay.py','native_current_stdlib_profile.py','native_current_context_profile.py','native_type_constructor_overlay.py','native_aggregate_completion_overlay.py','native_completion_errors_overlay.py'):
        controller=Path(__file__).with_name(name).resolve()
        inputs[str(controller)]=sha(controller)
    scalar_overlay=Path(__file__).with_name('native_cursor_scalar_overlay.py').resolve()
    inputs[str(scalar_overlay)]=sha(scalar_overlay)
    for overlay in (ir_overlay,sem_overlay,stdlib_overlay,completion_overlay,*context_overlays):
        inputs.update(overlay.get('auditedDependencies',{}))
    if registry_overlay:
        source_overlays.append(registry_overlay)
        inputs.update(registry_overlay['auditedDependencies'])
    if sem_overlay.get('declarationEffects'):
        inputs.update(sem_overlay['declarationEffects']['auditedDependencies'])
    inputs[str(Path(__file__).with_name('native_type_source_overlay.py').resolve())] = sha(Path(__file__).with_name('native_type_source_overlay.py'))
    inputs[str(Path(__file__).with_name('native_raw_body_overlay.py').resolve())] = sha(Path(__file__).with_name('native_raw_body_overlay.py'))
    inputs[str(Path(__file__).with_name('native_ast_overlay.py').resolve())] = sha(Path(__file__).with_name('native_ast_overlay.py'))
    inputs[str(Path(__file__).with_name('native_initializer_overlay.py').resolve())] = sha(Path(__file__).with_name('native_initializer_overlay.py'))
    inputs[str(Path(__file__).with_name('native_parser_ownership_overlay.py').resolve())] = sha(Path(__file__).with_name('native_parser_ownership_overlay.py'))
    inputs[str(Path(__file__).with_name('native_qualified_type_overlay.py').resolve())] = sha(Path(__file__).with_name('native_qualified_type_overlay.py'))
    inputs[str(Path(__file__).with_name('native_callable_overlay.py').resolve())] = sha(Path(__file__).with_name('native_callable_overlay.py'))
    inputs[str(Path(__file__).with_name('native_signature_overlay.py').resolve())] = sha(Path(__file__).with_name('native_signature_overlay.py'))
    assignment_overlay = Path(__file__).with_name('native_assignment_completion_overlay.py').resolve()
    inputs[str(assignment_overlay)] = sha(assignment_overlay)
    snapshot_overlay = Path(__file__).with_name('native_assignment_snapshot_overlay.py').resolve()
    inputs[str(snapshot_overlay)] = sha(snapshot_overlay)
    inputs[str(Path(__file__).with_name('native_index_overlay.py').resolve())] = sha(Path(__file__).with_name('native_index_overlay.py'))
    inputs.update({stack_overlay['source']:stack_overlay['sourceSha256'], stack_overlay['grammarSource']:stack_overlay['grammarSha256']})
    inputs[str(original_parser)] = parser_overlay['sourceSha256']
    inputs[str(original_lexer)] = lexer_overlay['sourceSha256']
    inputs.update({ast_overlay['source']:ast_overlay['sourceSha256'], ast_overlay['headerSource']:ast_overlay['headerSourceSha256'], ast_overlay['runtimeSource']:ast_overlay['runtimeSourceSha256']})
    inputs.update({row["source"]: row["sourceSha256"] for row in context_overlays})
    inputs[completion_overlay['composedFrom']] = completion_overlay['composedFromSha256']
    source_overlays.append(runtime_overlay)
    inputs[runtime_overlay['source']] = runtime_overlay['sourceSha256']
    inputs.update(runtime_overlay['sourceMaterials'])
    if span_runtime:
        source_overlays.append(span_runtime)
        inputs.update(span_runtime['sourceMaterials'])
    runtime_profiles = []
    ast_consumers = []
    started = time.monotonic()
    status = "failed"

    def run(command: list[str], name: str, timeout: int = 180, *, working_directory: Path | None = None) -> subprocess.CompletedProcess:
        commands.append(command)
        result = subprocess.run(command, env=env, cwd=working_directory or ide, capture_output=True, timeout=timeout)
        (output / (name + ".log")).write_bytes(result.stdout + result.stderr)
        if result.returncode:
            raise RuntimeError(f"{name} failed ({result.returncode}); see {output / (name + '.log')}")
        return result

    def unit_flags(source: Path, owned: bool) -> list[str]:
        flags = common + (strict if owned else shared)
        if source.parent == pp and source.name in ("xl6_package.c", "xl6_imports.c", "xl6_stdlib.c"):
            folder = {"xl6_package.c":"package", "xl6_imports.c":"compile", "xl6_stdlib.c":"stdlib"}[source.name]
            flags += ["-iquote",str(output / "frontend"),"-iquote",str(frontend / "src" / folder)]
        if span_runtime and source == ide / 'src/analysis/runtime.c':
            flags += ['-DXLS_RUNTIME_PAGE_SPANS=1', '-I' + str(Path(span_runtime['compiledSource']).parent)]
        # Relocated native TUs keep their original quote-include directory.
        # This is independent of source semantics and preserves local .inc
        # lookup without copying another set into the generated directory.
        for row in source_overlays:
            if row.get('compiledSource')==str(source) and row.get('source'):
                flags += ['-iquote',str(Path(row['source']).parent)]
        # Fixtures include generated native TUs through -I(frontend). Their
        # nested .inc files still need the original directories as fallbacks;
        # -iquote here would incorrectly select an uninstrumented original TU.
        if source.parent == ide/'tests':
            for directory in sorted({str(Path(row['source']).parent) for row in source_overlays if row.get('source')}):
                flags += ['-I'+directory]
        if source==ide/'tests/analysis_unified_semantic_test.c':
            flags+=['-DXLS_UNIFIED_CASES_DIRECTORY="'+(output/'unified-fixtures').as_posix()+'"','-I'+str(output/'unified-fixtures')]
        if source in loader_references:
            original_dir=frontend/('src/package' if source.name=='reference_xl6_package.c' else 'src/compile')
            flags+=['-include',str(loader_aliases),'-iquote',str(original_dir)]
        if source==ide/'tests/analysis_current_loader_test.c':flags+=['-DXLS_CURRENT_LOADER_DIRECTORY="'+(output/'loader-fixtures').as_posix()+'"']
        if source == ide / 'tests/project_reference_owner_fault_test.c':
            if not owner_coordinator:
                raise ValueError('missing owner publication fixture target')
            flags += ['-DXIDE_OWNER_REFERENCE_FIXTURE="' + owner_coordinator.as_posix() + '"']
        if source.stem in ('ir_table_graph','analysis_ir_table_graph_test','analysis_ir_unit_capture_test','analysis_ir_call_link_test','analysis_ir_control_link_test','analysis_ir_enum_link_test','analysis_ir_exit_range_test','analysis_ir_function_exit_test','analysis_ir_function_exit_contract_test'):
            flags += ['-I'+str(output/'ir_tables')]
        if source.stem in ('ir_node_link','analysis_ir_node_link_test'):
            flags += ['-I'+str(output/'ir_node_link')]
        if source.stem in ('ir_type_link','analysis_ir_type_link_test'):
            flags += ['-I'+str(output/'ir_type_link')]
        if source.stem == 'ir_record_link':
            flags += ['-I'+str(output/'ir_record_link')]
        return flags

    objects = {}
    try:
        from ir_table_schema import generate as generate_ir_tables, generate_test as generate_ir_table_test
        table_directory=output/'ir_tables';table_directory.mkdir()
        table_probe=table_directory/'native-header-probe.c'
        table_probe.write_bytes(b'#include "src/ir/xl6_ir.h"\n')
        result=run([str(cc),*unit_flags(ide/'src/analysis/ir_table_graph.c',True),
                    '-MM','-MT','xlsTableSchema',str(table_probe)],'ir-table-schema-deps')
        table_headers={}
        for path in dependencies(result.stdout.decode('utf8')):
            if path.suffix=='.h' and path.name.startswith('xl6_'):
                digest=sha(path);table_headers[str(path)]=path.read_text(encoding='utf8')
                if sha(path)!=digest or(str(path)in inputs and inputs[str(path)]!=digest):
                    raise RuntimeError('native table schema input changed: '+str(path))
                inputs[str(path)]=digest
        table_inc=table_directory/'ir-table-schema.inc'
        table_metadata=generate_ir_tables(table_headers,table_inc)
        inputs[str(table_inc)]=sha(table_inc)
        if not args.skip_tests:
            table_test_inc=table_directory/'ir-table-schema-test.inc'
            if generate_ir_table_test(table_headers,table_test_inc)!=table_metadata:
                raise RuntimeError('mixed native table fixture ownership schema')
            inputs[str(table_test_inc)]=sha(table_test_inc)
        table_schema_path=table_directory/'schema.json'
        table_schema_path.write_text(json.dumps(table_metadata,indent=2)+'\n',encoding='utf8')
        for path in (table_probe,table_schema_path,ide/'tools/ir_table_schema.py'):
            inputs[str(path)]=sha(path)
        from ir_node_reference_schema import generate as generate_ir_node_references
        link_directory=output/'ir_node_link';link_directory.mkdir()
        link_inc=link_directory/'ir-node-reference-schema.inc'
        link_headers={p:text for p,text in table_headers.items()
                      if Path(p).name in ('xl6_ir.h','xl6_foreign_call_contract.h')}
        link_metadata=generate_ir_node_references(link_headers,link_inc)
        link_schema=link_directory/'schema.json'
        link_schema.write_text(json.dumps(link_metadata,indent=2)+'\n',encoding='utf8')
        for path in (link_inc,link_schema,ide/'tools/ir_node_reference_schema.py',ide/'tools/ir_node_graph_schema.py'):
            inputs[str(path)]=sha(path)
        from ir_type_schema import generate as generate_ir_type_schema
        type_directory=output/'ir_type_link';type_directory.mkdir()
        type_metadata=generate_ir_type_schema(table_headers,type_directory)
        type_schema=type_directory/'schema.json'
        type_schema.write_text(json.dumps(type_metadata,indent=2)+'\n',encoding='utf8')
        for path in (type_directory/'ir-type-reference.inc',type_directory/'ir-type-compare.inc',type_schema,ide/'tools/ir_type_schema.py'):
            inputs[str(path)]=sha(path)
        from ir_record_schema import generate as generate_ir_record_schema
        call_directory=output/'ir_record_link';call_directory.mkdir()
        call_metadata=generate_ir_record_schema(table_headers,call_directory)
        call_schema=call_directory/'schema.json';call_schema.write_text(json.dumps(call_metadata,indent=2)+'\n',encoding='utf8')
        for path in (call_directory/'ir-record-records.inc',call_schema,ide/'tools/ir_record_schema.py'):
            inputs[str(path)]=sha(path)
        probe_sources = [ide / "src/analysis/runtime.c", frontend / "src/ast/xl6_ast.c"]
        if args.server:
            probe_sources.append(ide / "src/server/xlang_ls.c")
        for source in probe_sources:
            result = run([str(cc), *unit_flags(source, False), "-dM", "-E", str(source)], source.stem + "-runtime-features")
            features = {line.split()[1] for line in result.stdout.decode("utf-8").splitlines()
                        if line.startswith("#define ") and len(line.split()) > 1}
            debug_memory = "XRT_FEATURE_MEMORY_DEBUG" in features
            if debug_memory != (args.configuration == "Debug") or not {"XRT_MODULE_ALL", "XRT_FEATURE_VALUE"} <= features:
                raise RuntimeError("inconsistent native XRT runtime profile: " + str(source))
            runtime_profiles.append(dict(source=str(source), memoryDebug=debug_memory,
                macroSha256=hashlib.sha256(result.stdout).hexdigest()))
        for source, owned in sources:
            flags = unit_flags(source, owned)
            result = run([str(cc), *flags, "-MM", "-MT", "xlsObject", str(source)], source.stem + "-deps")
            unit_dependencies = dependencies(result.stdout.decode("utf-8"))
            if source.stem in ('ir_node_graph', 'analysis_ir_node_graph_test'):
                from ir_node_graph_schema import validate_dependencies
                graph_schema = validate_dependencies(unit_dependencies)
                schema_path = output / 'ir-node-graph-schema.json'
                if schema_path.exists() and json.loads(schema_path.read_text(encoding='utf8')) != graph_schema:
                    raise RuntimeError('mixed native node-graph ownership layouts: ' + str(source))
                schema_path.write_text(json.dumps(graph_schema,indent=2)+'\n',encoding='utf8')
                graph_guard = ide / 'tools/ir_node_graph_schema.py'
                inputs[str(graph_guard)] = sha(graph_guard)
            ast_headers = {path for path in unit_dependencies if path.name == 'xl6_ast.h'}
            if ast_headers:
                if ast_headers != {Path(ast_overlay['compiledHeader']).resolve()}:
                    raise RuntimeError('mixed native AST ownership layouts: ' + str(source))
                ast_consumers.append(dict(source=str(source),header=str(next(iter(ast_headers)))))
            for path in unit_dependencies:
                if path.name == 'xl6_ast.h' and path != Path(ast_overlay['compiledHeader']).resolve():
                    raise RuntimeError('mixed native AST ownership layouts: ' + str(path))
                digest = sha(path)
                if str(path) in inputs and inputs[str(path)] != digest:
                    raise RuntimeError(f"source changed during dependency discovery: {path}")
                inputs[str(path)] = digest
        inputs[str(cc)] = sha(cc)
        def compile_unit(item):
            source,owned=item
            target = output / (source.stem + ".o")
            run([str(cc), *unit_flags(source, owned), "-c", str(source), "-o", str(target)], source.stem,
                timeout=args.compile_timeout)
            return source.stem,target
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            for name,target in pool.map(compile_unit,sources):objects[name]=target
        ar = cc.with_name("ar.exe" if os.name == "nt" else "ar")
        core = output / "xlang-analysis-core.a"
        core_names = {Path(source).stem for source in FRONTEND_SOURCES} | {"runtime", "frontend_cancel", "frontend_ir_regions","frontend_symbols","frontend_entry_cache","module_store","entity_store","module_graph","input_view", "input_topology", "dependency_graph", "text", "context", "frontend_context", "frontend_raw_body", "ast_size", "ast_storage", "ast_materialize", "ast_clone", "ast_intern", "function_unit", "typed_module", "syntax", "session", "worker", "projection", "folding", "selection", "semantic", "signature", "signature_session", "check", "dispatch", "callable", "xls_native_callables", "input_batch", "frontend_overlay", "check_session", "dependency_session", "completion_session", "input_state", "diagnostic_paths"}
        core_names.update(("formatting", "frozen_inputs"))
        core_names.add("report_index")
        core_names.add("ir_node_graph")
        core_names.add("ir_table_graph")
        core_names.add("ir_node_link")
        core_names.add("ir_type_link")
        core_names.update(("ir_call_link","ir_record_link","ir_control_link","ir_enum_link"))
        members = [target for name, target in objects.items() if name in core_names]
        members.append(objects["semantic_tokens"])
        run([str(ar), "rcs", str(core), *map(str, members)], "archive")
        limited_index = output / "xl6_sem_index_limit.o"
        if not args.skip_tests:
            limited_flags = [flag for flag in common if flag != index_budget_flag]
            run([str(cc), *limited_flags, "-DXL6_INDEX_BYTES=1024u", *shared, "-c", str(generated_index),
                 "-o", str(limited_index)], "index-limit-fixture")
        suffix = ".exe" if os.name == "nt" else ""
        for name in (() if args.skip_tests else tests):
            program = output / (name + suffix)
            extra = [str(objects["document_sync"])] if name in ("document_sync_test", "diagnostic_stream_test") else []
            if name == 'analysis_ir_type_resource_test':
                extra += ['-Wl,--wrap='+f for f in ('xrtMalloc','xrtCalloc','xrtRealloc','xrtFree','xrtStrDup','xrtStrDupN','xrtArrayPush','xrtArrayResize','xrtMapSet','xrtStrBufReserve')]
            if name in ('analysis_ir_pipeline_test','analysis_ir_pipeline_contract_test','analysis_ir_pipeline_nodes_test','analysis_ir_call_cache_test','analysis_ir_call_cache_contract_test','analysis_ir_name_cache_test','analysis_ir_name_cache_contract_test','analysis_ir_handle_group_test','analysis_ir_handle_group_contract_test'):
                extra += ['-Wl,--wrap='+f for f in ('xrtMalloc','xrtCalloc','xrtRealloc','xrtFree','xrtStrDup','xrtStrDupN','xrtArrayPush','xrtArrayResize','xrtMapSet','xrtStrBufReserve')]
            if name == 'analysis_ir_node_graph_test':
                extra += ['-Wl,--wrap='+f for f in ('xrtMalloc','xrtCalloc','xrtFree')]
            if name in ('analysis_ir_table_graph_test','analysis_ir_node_link_test','analysis_ir_type_link_test','analysis_ir_unit_capture_test','analysis_ir_call_link_test','analysis_ir_control_link_test','analysis_ir_enum_link_test','analysis_ir_exit_range_test','analysis_ir_function_exit_test','analysis_ir_function_exit_contract_test'):
                extra += ['-Wl,--wrap='+f for f in ('xrtMalloc','xrtCalloc','xrtFree','xl6IrDumpModuleJson')]
            if name in ('analysis_ir_exit_range_test','analysis_ir_function_exit_test','analysis_ir_function_exit_contract_test'):extra+=['-Wl,--wrap=xrtRealloc']
            if name in ('analysis_ir_function_exit_test','analysis_ir_function_exit_contract_test'):extra+=['-Wl,--wrap='+f for f in ('xlsFrontendIrBuildMemo','xrtArrayPush','xrtArrayResize','xrtMapSet','xrtStrBufReserve')]
            if name in ("file_watch_test", "file_watch_lease_test"):extra += [str(objects["file_watch"])]
            if name == "file_watch_lease_test":extra += ["-Wl,--wrap="+f for f in ("malloc", "free", "__imp_ReadFile")]
            if name == "workspace_edit_select_test":extra += ["-Wl,--wrap="+f for f in ("malloc","xrtCalloc","xrtArrayResize","xlsTextCreate","xlsTextData")]
            if name == "workspace_edit_test":extra += ["-Wl,--wrap=xlsTextCreate"]
            if name == "workspace_edit_fault_test":extra += ["-Wl,--wrap="+f for f in ("malloc","calloc","xrtMalloc","xrtCalloc","xrtArrayResize","xrtStrBufReserve","xlsTextCreate")]
            if name == "workspace_edit_files_test":
                extra += [str(objects["workspace_edit_files"])]
                extra += ["-Wl,--wrap="+f for f in ("malloc","calloc","xrtCalloc","xrtArrayPush")]
            if name in ("workspace_edit_write_test", "workspace_edit_write_fault_test", "workspace_edit_file_export_test", "workspace_edit_spool_test", "workspace_edit_spool_guard_test", "workspace_edit_spool_fault_test"):
                extra += [str(objects[n]) for n in ("workspace_edit_files", "workspace_edit_spool", "state_file", "recovery_store", "recovery_backup")]
                extra += ["-Wl,--wrap="+f for f in ("malloc","calloc","xrtCalloc","xrtArrayPush")]
            if name in ("workspace_edit_write_test", "workspace_edit_write_fault_test"):
                extra += [str(objects["workspace_edit_write"])] + ["-Wl,--wrap=__imp_"+n for n in ("WriteFile", "FlushFileBuffers", "SetEndOfFile", "SetFileTime")]
            if name == "workspace_edit_write_fault_test":extra += ["-Wl,--wrap=xrtMalloc"]
            if name in ("workspace_edit_journal_test", "workspace_edit_journal_fault_test"):
                extra += [str(objects[n]) for n in ("workspace_edit_journal", "workspace_edit_write", "workspace_edit_files", "workspace_edit_spool", "state_file", "recovery_store", "recovery_backup")]
                extra += ["-Wl,--wrap="+n for n in ("malloc", "calloc", "xrtCalloc", "xrtArrayPush")]
                extra += ["-Wl,--wrap=__imp_"+n for n in ("WriteFile", "FlushFileBuffers", "ReadFile")]
            if name == "workspace_edit_journal_fault_test":extra += ["-Wl,--wrap=xrtMalloc"]
            if name == "workspace_edit_file_export_test":extra += ["-Wl,--wrap=__imp_ReadFile", "-Wl,--wrap=__imp_WriteFile"]
            if name == "workspace_edit_spool_guard_test":extra += ["-Wl,--wrap=xrtFileWriteAtomic", "-Wl,--wrap=__imp_FlushFileBuffers", "-Wl,--wrap=__imp_WriteFile"]
            if name == "workspace_edit_positions_fault_test":extra += ["-Wl,--wrap="+f for f in ("xrtMalloc","xrtCalloc")]
            if name == "analysis_source_text_test":extra.append("-Wl,--wrap=xlsInputBatchAt")
            if name == "analysis_ast_replacement_test":extra.append("-Wl,--wrap=xrtPoolFree")
            if name == "semantic_token_guards_test":extra.append("-Wl,--wrap=xlsSemanticTokensData")
            if name == "analysis_ir_projection_test" and frontend_materials.get('sourceRevision') in projection_revisions:extra+=['-Wl,--wrap=xrtFree','-Wl,--wrap=xrtStrDup']
            if name=='analysis_current_provider_test' and ir_overlay.get('irDependencyCohort') in ('current-ed78373d',UNIFIED_COHORT,C_INTEROP_COHORT,FINAL_COHORT):extra+=[str(objects['xl6_ir_lower'])]
            if name=='analysis_current_loader_test' and loader_references:
                extra += [str(objects[p.stem]) for p in loader_references]+['-Wl,--wrap=xrtMalloc']
            if name=='analysis_ir_callsite_test':extra+=['-Wl,--wrap=xrtArrayReserve','-Wl,--wrap=xrtArrayResize']
            if name=='analysis_function_pool_test':extra+=['-Wl,--wrap='+function for function in ('xlsAstStorageCreate','xlsAstStorageCloneNode','xlsAstCloneInStorage')]
            if name=='analysis_ir_capacity_test':extra+=['-Wl,--wrap=xrtRealloc']
            if name=='analysis_type_constructor_test':
                extra += ['-Wl,--wrap='+function for function in ('xrtCalloc','xrtStrDupN','xrtStrDup')]
            if name=='analysis_ir_derived_test' and '#define XLS_NATIVE_IR_DERIVED_PHASES 1' in (output/'frontend/xl6_ir.c').read_text(encoding='utf-8'):extra+=['-Wl,--wrap='+function for function in ('xrtCalloc','xrtArrayInit','xrtArrayResize','xrtArrayPush','xrtStrBufReserve')]
            if name in ('navigation_cache_test','navigation_function_reuse_test'):extra+=['-Wl,--wrap='+function for function in ('xrtCalloc','xrtStrDup','xlsSemanticCheckRetain','malloc','calloc','free','xrtMalloc','xrtRealloc','xrtArrayInit','xrtArrayReserve','xrtArrayResize','xrtStrBufAppend','xlsTextCreate','xlsSemanticIndexPointFact')]
            if name=='analysis_selection_test':extra+=['-Wl,--wrap=xrtCalloc','-Wl,--wrap=xrtArrayInit','-Wl,--wrap=xrtArrayPush']
            if name == "semantic_callable_family_test":extra.append("-Wl,--wrap=xrtMalloc")
            if name == "diagnostic_store_test":extra.append("-Wl,--wrap=xrtReadFull")
            if name == "semantic_reference_graph_test":extra += ["-Wl,--wrap=xrtMalloc","-Wl,--wrap=xrtFree"]
            if name == "analysis_index_limit_test":
                extra.append(str(limited_index))
            if name in ("analysis_completion_body_test", "analysis_completion_body_failure_test", "analysis_semantic_proof_test", "analysis_signature_test"):
                extra.append("-Wl,--wrap=xlsRawBodyMemoAdmit")
            if name == "analysis_syntax_storage_test":
                extra += ["-Wl,--wrap=xrtCalloc","-Wl,--wrap=xrtStrDupN"]
            if name == "analysis_ast_clone_test":
                extra.append("-Wl,--wrap=xrtMapGet")
            if name == "analysis_raw_body_projection_test":
                extra += [str(objects['syntax_raw_fixture']),'-Wl,--wrap=xlsAstMaterialize','-Wl,--wrap=xl6AstFree']
            if name == "analysis_completion_pool_fault_test":
                extra += ["-Wl,--wrap=" + function for function in (
                    "xrtStrDup", "xrtStrDupN", "xrtRealloc", "xrtFree", "xrtStrBufAppend", "xrtStrBufFree", "xrtMalloc")]
            if name == "analysis_typed_module_test":
                extra += ["-Wl,--wrap=xl6AstFree", "-Wl,--wrap=xlsTypedModuleTake", "-Wl,--wrap=xlsFrontendIrAstKey"]
            if name == "analysis_native_borrow_test":extra += ["-Wl,--wrap=xlsFrontendSemCheckMemoFinal"]
            if name == "analysis_model_source_test":extra += ["-Wl,--wrap=xlsFrontendSemCheckMemoFinal","-Wl,--wrap=xlsTypedModuleTakeBorrowed"]
            if name == "analysis_typed_identity_test":
                extra += ["-Wl,--wrap=xrtCalloc", "-Wl,--wrap=xrtFree", "-Wl,--wrap=xl6AstFree"]
            if name in ("analysis_composite_function_test", "analysis_typed_function_test"):
                extra += ["-Wl,--wrap="+function for function in (
                    "xrtMalloc","xrtCalloc","xrtRealloc","xrtFree","xrtStrDup","xrtArrayPush","xrtArrayResize",
                    "xrtArrayReserve","xrtArrayUnit","xrtMapSet","xrtMutexInit","xrtMutexLock","xlsAstClone","xl6AstFree")]
            if name == "analysis_function_index_asset_test":
                extra += ["-Wl,--wrap="+function for function in (
                    "xrtRealloc","xrtFree","xrtCalloc","xlsFrontendIndexCreate","xlsFrontendIndexCreateCached","xlsFrontendIndexBindFunctions")]
            if name == "analysis_index_canonical_test":
                extra += ["-Wl,--wrap=xl6AstFree"]
            if name == "analysis_semantic_final_input_test":
                extra += ["-Wl,--wrap=xrtCalloc", "-Wl,--wrap=xrtFree",
                          "-Wl,--wrap=xrtStrBufReserve", "-Wl,--wrap=xrtStrBufFree"]
            if name == "analysis_ir_input_test":
                extra += ["-Wl,--wrap=" + function for function in (
                    "xlsFrontendIrResultBuildTypedCheckedExits", "xlsFrontendIrResultBuildTypedChecked", "xrtCalloc", "xrtFree", "xrtArrayResize",
                    "xrtArrayUnit", "xrtStrBufReserve", "xrtStrBufFree", "xrtMapSet")]
            if name == "analysis_semantic_alias_reads_test":
                extra += ["-Wl,--wrap=" + function for function in (
                    "xrtStrDup", "xrtStrBufReserve", "xrtArrayPush", "xrtArrayResize")]
            if name in ("analysis_ir_persistent_fault_test", "analysis_typed_module_fault_test"):
                extra += ["-Wl,--wrap=" + function for function in (
                    "xrtMalloc", "xrtCalloc", "xrtRealloc", "xrtFree", "xrtStrBufReserve", "xrtStrBufFree",
                    "xrtArrayPush", "xrtArrayResize", "xrtArrayReserve", "xrtArrayUnit", "xrtMapSet")]
                if name == "analysis_typed_module_fault_test":extra.append("-Wl,--wrap=xl6AstFree")
            if name=='navigation_function_reuse_test':extra+=['-Wl,--wrap=xlsProjectionAcquirePrevious','-Wl,--wrap=xlsProjectionRelease']
            if name=='workspace_discovery_publish_test':extra+=['-Wl,--wrap=xideIoOpen','-Wl,--wrap=xrtClose']
            if name in ('workspace_symbol_frame_test','workspace_reference_frame_test'):extra+=['-Wl,--wrap=xideIoOpen','-Wl,--wrap=xrtClose','-Wl,--wrap=xideIoStat','-Wl,--wrap=xideIoReceiptStat']
            if name in HOST_TESTS:
                extra += [str(objects[Path(source).stem]) for source in SERVER_SOURCES
                          if Path(source).stem != "xlang_ls" and
                          not (name == "workspace_discovery_test" and Path(source).stem == "workspace_discovery") and
                          not (name == "workspace_discovery_publish_test" and Path(source).stem == "rename_candidate") and
                          not (name == "model_decode_batch_test" and Path(source).stem == "workspace") and
                          not (name == "semantic_rename_target_test" and Path(source).stem == "semantic_rename") and
                          not (name == "rename_plan_test" and Path(source).stem == "rename_plan") and
                          not (name in ("rename_scope_test", "rename_provider_test") and Path(source).stem == "rename_scope") and
                          not (name in ("language_input_import_test", "language_input_batch_test", "snapshot_report_test", "reference_capture_test", "reference_graph_capture_test", "declaration_capture_test", "project_reference_owner_fault_test", "language_native_cancel_test") and Path(source).stem == "language_snapshot") and
                          not (name == "path_identity_batch_test" and Path(source).stem == "path") and
                          not (name == "workspace_symbol_index_test" and Path(source).stem == "workspace_symbol_index") and
                          not (name in ("workspace_symbols_test", "workspace_symbol_refresh_test", "workspace_symbols_shared_test", "workspace_symbol_frame_test") and Path(source).stem == "workspace_symbols") and
                          not (name == "workspace_symbol_wire_test" and Path(source).stem == "workspace_symbol_wire") and
                          not (name in ("semantic_dispatch_family_test", "semantic_callable_family_test", "semantic_reference_graph_test", "semantic_reference_merge_test", "semantic_family_references_test", "semantic_binding_check_test", "semantic_lookup_test", "semantic_reference_shard_test", "declaration_symbols_test", "navigation_function_budget_test") and Path(source).stem == "semantic_definition") and
                          not (name in ("workspace_reference_frame_test", "project_reference_budget_test", "reference_path_index_test", "project_reference_parallel_test", "project_reference_owner_fault_test", "project_rename_workspace_test", "project_reference_family_test", "project_family_references_test", "project_rename_plan_test", "project_rename_at_test", "project_rename_recheck_test", "project_rename_result_test", "project_rename_input_import_test", "project_rename_provider_test") and Path(source).stem == "project_references")]
            if name in ("project_rename_result_test", "project_rename_input_import_test", "project_rename_provider_test"):
                extra.extend(("-Wl,--wrap=xrtValueDeepClone", "-Wl,--wrap=xrtValueObjectSetNew"))
            if name == "project_reference_owner_fault_test":
                extra.append(str(objects['owner_snapshot_fault']))
            if name == "rename_candidate_test":
                extra.append("-Wl,--wrap=xideLspFrame")
            if name == "project_prepare_rename_test":
                extra.extend(("-Wl,--wrap=xlsDependencyCaptureValidate", "-Wl,--wrap=xideLanguageInputGuardValidate"))
            if name == "language_native_cancel_test":
                extra.append("-Wl,--wrap=xlsQueryCancel")
            if name in ("workspace_edit_positions_test", "workspace_edit_positions_fault_test"):
                extra.append(str(objects["workspace_edit_positions"]))
            if name in CLIENT_TESTS:
                # The stream fixture privately owns its actor for deterministic
                # gates. Other client fixtures need only the pure decoders.
                extra += [str(objects[Path(source).stem]) for source in CLIENT_TEST_SOURCES
                          if Path(source).stem != "diagnostic_stream" and
                          not (name == "reference_results_test" and Path(source).stem == "reference_results") and
                          not (name == "workspace_search_result_test" and Path(source).stem == "workspace_search_result")]
                sync_object = str(objects["document_sync"])
                if sync_object not in extra:extra.append(sync_object)
            if name in ("analysis_dependency_capture_test", "analysis_dependency_session_test", "analysis_dependency_worker_test"):
                # Observe real original semantic/IR entry calls in this fixture
                # only;the dependency snapshot must invoke neither stage.
                extra += ["-Wl,--wrap=xl6SemCheckModuleWithIndex",
                          "-Wl,--wrap=xl6IrBuildModuleFromAst"]
            if name == "analysis_topology_clone_fault_test":
                extra += ["-Wl,--wrap=" + function for function in (
                    "xrtMalloc", "xrtCalloc", "xrtFree", "xrtArrayInit",
                    "xrtArrayReserve", "xrtArrayPush", "xrtArrayUnit")]
            if name == "analysis_qualified_type_ranges_test":
                extra += ["-Wl,--wrap=" + function for function in (
                    "xrtMalloc", "xrtCalloc", "xrtRealloc", "xrtFree")]
            run([str(cc), str(objects[name]), *extra, str(core), "-Wl,--gc-sections", *libraries, "-o", str(program)], name + "-link")
            # The dense canonical matrix compares full fresh AST/index/IR
            # across repeated512-function single/imported edits. Its total
            # fixture duration is separate from per-request performance gates.
            if not args.build_only:
                result = run([str(program), *native_test_arguments(name, output)], name + "-run",
                             native_test_timeout(name), working_directory=output)
                if not native_test_passed(result.stdout):
                    raise RuntimeError(f"missing test completion receipt: {name}")
                runs.append(dict(name=name,stdout=result.stdout.decode("utf-8")))
            outputs[program.name] = sha(program)
        if args.server:
            program = output / ("xlangs.exe" if os.name == "nt" else "xlang-ls")
            server_objects = [str(objects[Path(source).stem]) for source in SERVER_SOURCES]
            run([str(cc), *server_objects, str(core), "-Wl,--gc-sections", *libraries, "-o", str(program)], "server-link")
            outputs[program.name] = sha(program)
        if os.name == "nt":
            for name in outputs:
                result = run([str(cc.with_name("objdump.exe")), "-p", str(output / name)], name + "-imports")
                names = [line.split("DLL Name:",1)[1].strip() for line in result.stdout.decode().splitlines() if "DLL Name:" in line]
                if not names or any(name.lower() in ("xge.dll", "xlc.dll") for name in names):
                    raise RuntimeError("standalone runtime ownership failed: " + name)
                imports[name] = names
        if any(sha(Path(path)) != digest for path, digest in inputs.items()):
            raise RuntimeError("source or toolchain changed during the build")
        outputs[core.name] = sha(core)
        status = "passed"
    finally:
        report = dict(schema=1,status=status,scope="standalone native C/XRT shared analysis with private AST ownership; full LSP/performance/delivery goal remains incomplete",
                      frontendRoot=str(frontend),compiler=str(cc),compilerSha256=sha(cc),inputs=inputs,outputs=outputs,
                      configuration=args.configuration,serverBuilt=args.server,testsBuilt=not args.skip_tests,
                      windowsApiTarget="0x0601" if os.name == "nt" else None,
                      testsRun=not args.skip_tests and not args.build_only,compilerJobs=args.jobs,
                      commands=commands,runs=runs,imports=imports,elapsedSeconds=time.monotonic()-started)
        report["sourceOverlays"] = source_overlays
        report["frontendMaterials"] = frontend_materials
        report["runtimeProfiles"] = runtime_profiles
        report["privateAstConsumers"] = ast_consumers
        report["objectOutputs"] = {str(path.resolve()):sha(path) for path in objects.values() if path.is_file()}
        (output / "build-result.json").write_text(json.dumps(report,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    print(json.dumps(dict(status=status,report=str(output / "build-result.json")),ensure_ascii=False))


if __name__ == "__main__":
    main()
