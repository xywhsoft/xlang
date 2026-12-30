"""Audit the offline xwork surface against the full xwork object and its five peer packages."""

import argparse
import json
import os
from pathlib import Path
import re

from check_xhttp_client import verify
from check_xhttp_policy import artifacts
from check_xjwt import ROOT, run, sha256
from check_xwork_host import check as check_object
from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT
from stage_xjwt_dynamic import write_text
from xrt_declaration_probe import declaration_probe, field_layout, single


BINDINGS = ROOT / "lib/bindings"
PACKAGE = BINDINGS / "xwork"
DEPENDENCIES = ("xhttp", "xhttp-policy", "xhttp-client", "xllm", "xllm-session")
PEERS = (*DEPENDENCIES, "xwork")
CONTRACTS = {"errors": "xwork error names passed", "config": "xwork runtime limits and independent configurations passed",
             "allocations": "xwork allocation and retry passed",
    "runtime": "xwork retained runtime, snapshots and diagnostics passed",
    "tasks": "xwork scheduled task transitions, lookup and retained strings passed",
    "wait_tasks": "xwork wait array, completion precedence and cancellation passed",
    "task_output": "xwork byte windows, cursor bounds and invalid read behavior passed",
    "task_events": "xwork task revisions, bounded history and event cursors passed",
    "restore_task": "xwork pending and interrupted restoration passed",
    "task_reject": "xwork ABI, limits, invalid strings and released owners passed",
    "snapshot_values": "xwork task status and event summaries survive closure and reject missing rows",
    "snapshot_threads": "xwork task and event snapshot readers outlive the runtime passed",
    "recurrence": "xwork recurrence defaults, boundaries and elapsed time passed",
    "schedule_registry": "xwork schedule registration, rollback, restore and retained strings passed",
    "schedule_claim": "xwork due selection, active limits and manual claims passed",
    "schedule_calendar": "xwork local calendar, UTC offset and weekday mask passed",
    "schedule_missed": "xwork skip, coalescing, bounded catch-up and cursor restoration passed",
    "schedule_limits": "xwork schedule rejection, lifetime quota and cross-owner failures passed",
    "schedule_overlap": "xwork schedule skip and queue-one overlap policies passed",
    "tool_output": "xwork tool text, binary copies and replacement passed",
    "file_scope": "xwork file scope, independent retention and path checks passed",
    "artifact_store": "xwork anchored artifact store and closed directory rejection passed",
    "preview_budget": "xwork shared preview budget and detached snapshots passed",
    "process_output": "xwork output snapshots and separate streams passed",
    "output_limit": "xwork merged output, byte quota and incomplete drain passed",
    "output_files": "xwork anchored output files, active claims and bounded cleanup passed",
    "output_spill": "xwork lazy spill, cloned root, omitted preview and absent storage passed",
    "scope_threads": "xwork independent concurrent scope references passed",
    "agent": "xwork agent and retained definition passed",
    "agent_session": "xwork session retention, cancellation and explicit close passed",
    "agent_catalog": "xwork catalog changes, generation and retained rows passed",
    "definition": "xwork definition defaults, validation, retention and option boundaries passed",
    "workspace": "xwork agent workspace, borrowed client and watchdog passed",
    "agent_direct": "xwork direct creation and exclusive external driver passed",
    "batch_parallel": "xwork batch permissions and retained rows passed",
    "batch_schedule": "xwork batch catalog generations and serialization passed",
    "batch_limits": "xwork batch empty, unknown, limit and closed input passed",
    "batch_response": "xwork batch from local model response passed",
    "subagent_policy_contract": "xwork subagent scalar policies passed",
    "subagent_refresh": "xwork reusable subagent record passed",
    "subagent_catalog": "xwork retained subagent catalog and metadata passed",
    "subagent_roster_contract": "xwork packed subagent roster copies and growth passed",
    "subagent_reject": "xwork subagent validation and atomic rejection passed",
    "subagent_legacy_contract": "xwork legacy subagent registration and removal passed",
    "toolcb_disconnect": "xwork disconnected and foreign-thread handlers refused before dispatch passed",
    "toolcb_image": "xwork self-disconnecting closure and copied binary tool output passed",
    "toolcb_replace": "xwork atomic catalog replacement, stale handlers and retained rows passed",
    "toolcb_writer": "xwork permission, tool result, request identity and artifact round trip passed",
    "owner_authorization": "xwork scoped MCP authorization, invalid header and retained runtime passed",
    "owner_limit": "xwork zero process budget refuses before execution passed",
    "owner_process": "xwork process lease released after synchronous command passed",
    "owner_spawn": "xwork process lease released after agent destruction and managed task release passed",
    "driver_isolated_child": "xwork isolated child session and independent tool catalog passed",
    "driver_forced_compact": "xwork forced compaction commits a validated summary passed",
    "document_write": "xwork new document and existing line endings passed",
    "executor_tools": "xwork bound executor, real tool call, busy exclusion and copied schema passed",
    "executor_close": "xwork executor releases after closed session and run alias passed",
    "agent_phase_tools": "xwork six callback slots, tool phases and prepare veto passed",
    "agent_model_contract": "xwork route refusal, request limits and scoped views passed",
    "draft_recovery": "xwork isolated stream replacement and argument correction passed",
    "model_reconnect": "xwork keyed reconnect, ownership, cancellation and refusal passed",
    "reconnect_nested": "xwork shared observer, nested route rollback and slot reuse passed",
    "agent_phase_contract": "xwork prepared runs, final status, recovery and expired views passed",
    "tool_policy_contract": "xwork permission, fallback, hooks and expiry passed",
    "tool_policy_lifetime": "xwork reusable callbacks, rollback and final release passed",
    "observer_contract": "xwork synchronous event views, cancellation and reentry passed",
    "observer_lifetime": "xwork observer retention, rollback and worker refusal passed",
    "async_callbacks": "xwork worker rejects language callbacks before handing off writer passed",
    "async_cancel": "xwork idempotent cancellation of active model request passed",
    "async_closed": "xwork refuses worker start after writer closed passed",
    "async_driver": "xwork worker releases writer and prevents concurrent hook installation passed",
    "async_drop": "xwork active run destruction joins worker before restoring writer passed",
    "async_guards": "xwork asynchronous writer exclusion, repeated start and terminal release passed",
    "async_loopback": "xwork worker copied user parts, timed wait, second wait and session release passed",
    "mcp_catalog": "xwork MCP registration, offline status, disabled state and retained info passed",
    "preview_limits": "xwork caller preview bounds, short result and writer expiry passed",
    "skill_identity": "xwork skill result reuse checks complete text and arguments passed",
    "skill_reentry": "xwork skill page reuse and reentrant authorization passed",
    "skill_search": "xwork skill priority, paging, version and dependency revocation passed",
    "skill_read": "xwork skill resource boundaries and revocation during read passed",
    "skill_fields": "xwork skill fields and replacement bounds passed",
    "mcp_selection_record": "xwork MCP selection copy and fixed field bounds passed",
    "mcp_client": "xwork MCP stdio configuration and client-independent metadata passed",
    "mcp_agent": "xwork MCP agent scope, discovery and idle mutation passed",
    "mcp_replace": "xwork MCP atomic source replacement, HTTP config and duplicate rollback passed",
    "artifact_chunks": "xwork artifact ownership, bounded reads, EOF and byte identity passed",
    "artifact_missing": "xwork missing artifact and empty chunk passed",
    "notice_lifetime": "xwork notices consumed once and independent of released task storage passed",
    "run_lifetime": "xwork model reply, busy claim, cleared output and retained result passed",
    "run_child_limits": "xwork isolated child budgets and empty catalog guards passed",
    "resume_preflight": "xwork resume rejects partial or duplicate decisions and copies the batch passed",
    "finish_once": "xwork interrupted tail checks exact sequence and closes once",
    "resume_verify": "xwork uncertain effects keep verification enabled passed",
    "recovery_calls": "xwork recovery snapshot retention and unavailable tools passed",
    "recovery_busy": "xwork recovery requires idle agent passed",
    "recovery_generation": "xwork recovery follows tool generations passed",
}
EXAMPLES = {
    "error_names": "context timeout", "runtime_limits": "64 4096 256", "independent_limits": "3 64",
    "open_runtime": "0 0",
    "retry_limits": "invalid_argument 0",
    "retain_runtime": "0",
    "task_steps": "1 0",
    "task_progress": "0 1 2",
    "task_snapshot": "整理书目 0",
    "result_pages": "2 3 5",
    "task_history": "1 2 3",
    "event_gap": "1 2 3",
    "wait_any": "-4 0",
    "restore_interrupted": "1 6",
    "next_once": "1000000 exhausted",
    "weekly_calendar": "1772587800000000",
    "register_schedule": "1 1000000",
    "claim_schedule": "1000000 61000000",
    "trigger_disabled": "manual 3000000",
    "missed_schedule": "0 1 2",
    "schedule_rollback": "更新索引 整理书目",
    "resume_schedule": "整理书目 61000000",
    "tool_text": "查到两条 0",
    "tool_bytes": "image/png 3",
    "share_scope": "shared",
    "store_root": "ready",
    "process_limits": "512 4096 65536",
    "preview_streams": "pr failur",
    "separate_output": "ok warn",
    "output_budget": "6 4 output_limit",
    "collect_output": "active removed",
    "agent_defaults": "8 4 120000",
    "agent_definition": "invalid_argument ready",
    "agent_offline": "0 0",
    "agent_tools": "read builtin",
    "workspace_scope": "true false",
    "catalog_sources": "builtin 0",
    "replace_runtime_tools": "books count_books db",
    "agent_generation": "read books",
    "agent_model": "收到 书目 3",
    "recover_draft": "重新生成\ncomplete 2 1",
    "step_recovery": "run 1 exhausted\nstep 2 三本书",
    "reconnect_model": "重连\n收到 2 0",
    "agent_phases": "prepare false\nfinished 0\n收到 书目",
    "tool_permissions": "allow count_books\nbefore count_books\nafter true\n三本书 2",
    "agent_events": "start 1\ntokens 5\ndone\n已完成",
    "agent_driver": "busy ready",
    "watch_tasks": "0 1 0",
    "tool_batch": "2 1",
    "batch_order": "0 0 books\n1 1 books",
    "batch_resource": "books.txt 1",
    "batch_keep": "read index.txt",
    "subagent_defaults": "8 120000 65536 true",
    "subagent_skills": "reader read review",
    "subagent_roster": "2 0",
    "subagent_policy": "8 120000 true",
    "refresh_subagent": "reader 核对书名\n保留 reader\neditor 整理索引",
    "subagent_snapshot": "reader 检查书目",
    "subagent_legacy": "1\n0",
    "toolcb_register": "count_books",
    "toolcb_call": "三本书 2",
    "save_tool_artifact": "9 三本书",
    "return_tool_image": "image/png 70",
    "read_only_child": "indexed 1 0",
    "limit_recovery": "true false 2",
    "compact_history": "0 1 true",
    "owner_auth": "books",
    "owner_budget": "2 0 0 0",
    "executor_session": "true true 0",
    "async_status": "true true false\n0",
    "async_loop": "true true\nwelcome 5 2",
    "async_resume": "true true 2",
    "tool_preview": "true true false",
    "skill_reuse": "true false\nfalse true",
    "skill_catalog": "Inspect build alpha",
    "skill_resource": "xwork skill resource read",
    "skill_page": "one two",
    "skill_document": "xwork skill document read",
    "skill_expand": "xwork literal skill expansion passed",
    "mcp_selection": "library count 64",
    "mcp_stdio": "books false 0",
    "mcp_registry": "本地书目 false false\ntrue true\n0",
    "mcp_sources": "2 0 2\n2 0",
    "mcp_scope": "3\ntools builtin.mcp",
    "mcp_local_catalog": "library count restored 1",
    "mcp_stdio_count": "three books",
    "read_artifact": "1 read 64\n16 false\n16 true true",
    "collect_notices": "bookcase 整理完成\n0",
    "run_offline": "已完成 1 5\n2",
    "resume_decision": "1\n0 已完成",
    "resume_group": "2 0 已完成",
    "finish_interrupted": "true 0",
    "resume_turn": "已完成 2 1",
    "recovery_pending": "id-1 read true",
    "recovery_unknown": "read true true\nunavailable false false",
    "recovery_refresh": "1 0",
}
CONTROLS = {"runtime_control": ("runtime_peer.c", "0"),
            "recovery_consent": ("recovery_peer.c", "xwork per-step budgets and independent header EOF consent passed"),
            "exchange_thread": ("exchange_peer.c", "xwork rejects off-thread exchange and preserves creator access")}


SIGNATURES = {
    "Skill": [
        "xwork_skill_document *xworkSkillParse(const char *Text, size_t Bytes, xwork_error *Error)",
        "void xworkSkillDestroy(xwork_skill_document *Document)",
        "bool xworkSkillInfo(const xwork_skill_document *Document, xwork_skill_info *Info)",
        "bool xworkSkillResourcePathValid(const char *Path)",
        "size_t xworkSkillHeaderBytes(const char *Text, size_t Bytes, bool EndOfFile)",
        ("char *xworkSkillExpand(const char *Text, const char *Directory, const char *Arguments, const char "
         "*const *Names, size_t NameCount, xwork_error *Error)"),
    ],
    "SkillCatalog": [
        ("xwork_skill_catalog *xworkSkillCatalogCreate(const xwork_skill_source *Sources, size_t Count, "
         "xwork_error *Error)"),
        "void xworkSkillCatalogDestroy(xwork_skill_catalog *Catalog)",
        ("size_t xworkSkillSearch(const xwork_skill_catalog *Catalog, const xwork_skill_access *Access, const "
         "char *Query, size_t *Cursor, xwork_skill_selection *Items, size_t Capacity)"),
        ("char *xworkSkillInvoke(const xwork_skill_catalog *Catalog, const xwork_skill_access *Access, const "
         "char *Id, const char *ExpectedDigest, const char *Arguments, xwork_error *Error)"),
        ("bool xworkSkillRead(const xwork_skill_catalog *Catalog, const xwork_skill_access *Access, const "
         "char *Id, const char *ExpectedDigest, const char *Path, size_t Limit, void **Buffer, size_t *Bytes, "
         "xwork_error *Error)"),
    ],
    "Work": [
        "bool xworkPathIsProtected(const char* sPath)",
        "void xworkRuntimeConfigInit(xwork_runtime_config* pConfig)",
        "const char* xworkErrorCodeName(xwork_error_code eCode)",
    ],
    "WorkError": [
        "void xworkErrorInit(xwork_error* pError)",
    ],
    "ScheduleConfig": [
        "void xworkScheduleConfigInit(xwork_schedule_config* pConfig)",
        ("bool xworkScheduleNextOccurrence(const xwork_schedule_config* pConfig, int64_t iAfterExclusiveUs,"
         " int64_t* piNextOccurrenceUs, bool* pbHasOccurrence, xwork_error* pError)"),
    ],
    "ScheduleInfo": [
        "void xworkScheduleInfoInit(xwork_schedule_info* pInfo)",
    ],
    "ScheduleClaim": [
        "void xworkScheduleClaimInit(xwork_schedule_claim* pClaim)",
    ],
    "Runtime": [
        "bool xworkRuntimeSetMcpAuthorizationProvider(xwork_runtime* pRuntime, xwork_mcp_authorization_fn OnAuthorize, void* pData)",
        "bool xworkRuntimeRegisterTool(xwork_runtime* pRuntime, const xwork_tool_definition* pDefinition, xwork_error* pError)",
        "bool xworkRuntimeReplaceToolsBySource(xwork_runtime* pRuntime, const char* sSource, const xwork_tool_definition* pDefinitions, size_t iCount, size_t* piRemoved, xwork_error* pError)",
        "bool xworkRuntimeArtifactGetInfo(xwork_runtime* pRuntime, uint64_t uArtifactId, xwork_artifact_info* pInfo)",
        "bool xworkRuntimeArtifactAt(xwork_runtime* pRuntime, size_t iIndex, xwork_artifact_info* pInfo)",
        "bool xworkRuntimeReadArtifact(xwork_runtime* pRuntime, uint64_t uArtifactId, uint64_t uOffset, size_t iMaxBytes, xwork_artifact_chunk* pChunk, xwork_error* pError)",
        "bool xworkRuntimeConfigureToolRecovery(xwork_runtime* Runtime, const char* ToolName, bool RetrySafeRead, xwork_error* Error)",
        "bool xworkRuntimeUnregisterTool(xwork_runtime* pRuntime, const char* sName, xwork_error* pError)",
        ("bool xworkRuntimeConfigureToolConcurrency(xwork_runtime* pRuntime, const xwork_tool_concurrency_config* pConfig,"
         " xwork_error* pError)"),
        ("bool xworkRuntimeRegisterSchedule(xwork_runtime* pRuntime, const xwork_schedule_config* pConfig,"
         " xwork_error* pError)"),
        ("bool xworkRuntimeRestoreSchedule(xwork_runtime* pRuntime, const xwork_schedule_info* pInfo,"
         " xwork_error* pError)"),
        ("bool xworkRuntimeReplaceSchedule(xwork_runtime* pRuntime, const xwork_schedule_config* pConfig,"
         " xwork_error* pError)"),
        ("bool xworkRuntimeRevertScheduleReplacement(xwork_runtime* pRuntime, const char* sScheduleId,"
         " uint64_t uCurrentGeneration, uint64_t uPreviousGeneration, xwork_error* pError)"),
        ("bool xworkRuntimeSetScheduleEnabled(xwork_runtime* pRuntime, const char* sScheduleId, bool"
         " bEnabled, xwork_error* pError)"),
        ("bool xworkRuntimeUnregisterSchedule(xwork_runtime* pRuntime, const char* sScheduleId, xwork_error*"
         " pError)"),
        ("bool xworkRuntimeScheduleGetInfo(xwork_runtime* pRuntime, const char* sScheduleId,"
         " xwork_schedule_info* pInfo)"),
        "bool xworkRuntimeScheduleAt(xwork_runtime* pRuntime, size_t iIndex, xwork_schedule_info* pInfo)",
        ("bool xworkRuntimeClaimDueSchedule(xwork_runtime* pRuntime, int64_t iNowUs, xwork_schedule_claim*"
         " pClaim, bool* pbClaimed, int64_t* piNextWakeAtUs, xwork_error* pError)"),
        ("bool xworkRuntimeTriggerSchedule(xwork_runtime* pRuntime, const char* sScheduleId, int64_t iNowUs,"
         " xwork_schedule_claim* pClaim, xwork_error* pError)"),
        "xwork_runtime* xworkRuntimeCreate(const xwork_runtime_config* pConfig, xwork_error* pError)",
        "xwork_runtime* xworkRuntimeRef(xwork_runtime* pRuntime)",
        "void xworkRuntimeRelease(xwork_runtime* pRuntime)",
        "size_t xworkRuntimeTaskCount(const xwork_runtime* pRuntime)",
        "size_t xworkRuntimeArtifactCount(xwork_runtime* pRuntime)",
        "bool xworkRuntimeRegisterMcpServer(xwork_runtime* pRuntime, const xwork_mcp_server_config* pConfig, xwork_error* pError)",
        "bool xworkRuntimeReplaceMcpServersBySource(xwork_runtime* pRuntime, const char* sSource, const xwork_mcp_server_config* pConfigs, size_t iConfigCount, size_t* piReplaced, xwork_error* pError)",
        "bool xworkRuntimeSetMcpServerEnabled(xwork_runtime* pRuntime, const char* sServerId, bool bEnabled, xwork_error* pError)",
        "bool xworkRuntimeDisconnectMcpServer(xwork_runtime* pRuntime, const char* sServerId, xwork_error* pError)",
        "bool xworkRuntimeUnregisterMcpServer(xwork_runtime* pRuntime, const char* sServerId, xwork_error* pError)",
        "bool xworkRuntimeMcpServerGetInfo(xwork_runtime* pRuntime, const char* sServerId, xwork_mcp_server_info* pInfo)",
        "bool xworkRuntimeRefreshMcpServer(xwork_runtime* pRuntime, const char* sServerId, xcancel* pCancel, uint64_t uDeadline, xwork_error* pError)",
        "bool xworkRuntimeMcpRead(xwork_runtime* Runtime,const char* Server,const char* Method, const char* Params,xcancel* Cancel,uint64_t Deadline,char** Result,xwork_error* Error)",
        "char* xworkRuntimeMcpDescribe(xwork_runtime* Runtime,const char* Server,xwork_error* Error)",
        "size_t xworkRuntimeMcpServerCount(xwork_runtime* pRuntime)",
        "size_t xworkRuntimeScheduleCount(xwork_runtime* pRuntime)",
        "xwork_task_snapshot* xworkRuntimeTaskSnapshot(xwork_runtime* pRuntime, uint64_t uOwnerAgentId, xwork_error* pError)",
        ("xwork_event_snapshot* xworkRuntimeEventSnapshot(xwork_runtime* pRuntime, uint64_t uAfterEventId, "
         "size_t iLimit, xwork_error* pError)"),
        "xwork_tool_catalog* xworkRuntimeToolCatalogSnapshot(xwork_runtime* pRuntime)",
        ("bool xworkRuntimeReadTaskOutput(xwork_runtime* pRuntime, uint64_t uTaskId, uint64_t uStdoutOffset, "
         "uint64_t uStderrOffset, uint64_t uResultOffset, size_t iMaxBytes, xwork_task_output* pOutput, xwork_error* pError)"),
        ("bool xworkRuntimeReadTaskEvents(xwork_runtime* pRuntime, uint64_t uTaskId, uint64_t uAfterRevision, "
         "xwork_task_event* pEvents, size_t iCapacity, size_t* piCount, uint64_t* puNextRevision, bool* pbHistoryLost, xwork_error* pError)"),
        ("xwork_result xworkRuntimeWaitTasks(xwork_runtime* pRuntime, const uint64_t* puTaskIds, "
         "size_t iTaskCount, xwork_task_wait_mode eMode, uint64_t uDeadline, xcancel* pCancel, uint64_t* puCompletedTaskId, xwork_error* pError)"),
        ("bool xworkRuntimeCreateScheduledTask(xwork_runtime* pRuntime, const xwork_scheduled_task_config* pConfig, uint64_t* puTaskId, xwork_error* pError)"),
        "bool xworkRuntimeStartScheduledTask(xwork_runtime* pRuntime, uint64_t uTaskId, xwork_error* pError)",
        ("bool xworkRuntimeFinishScheduledTask(xwork_runtime* pRuntime, uint64_t uTaskId, "
         "xwork_result eResult, const char* sResult, xwork_error* pError)"),
        "bool xworkRuntimeCancelTask(xwork_runtime* pRuntime, uint64_t uTaskId, xwork_error* pError)",
        "bool xworkRuntimeReleaseTask(xwork_runtime* pRuntime, uint64_t uTaskId, xwork_error* pError)",
        ("bool xworkRuntimeRestoreTask(xwork_runtime* pRuntime, const xwork_task_info* pInfo, "
         "uint64_t* puTaskId, xwork_error* pError)"),
    ],
    "ToolCatalog": [
        "bool xworkToolCatalogToolAt(const xwork_tool_catalog* pCatalog, size_t iIndex, xwork_tool_info* pInfo)",
        "xwork_tool_catalog* xworkToolCatalogRef(xwork_tool_catalog* pCatalog)",
        "void xworkToolCatalogRelease(xwork_tool_catalog* pCatalog)",
        "uint64_t xworkToolCatalogGeneration(const xwork_tool_catalog* pCatalog)",
        "size_t xworkToolCatalogCount(const xwork_tool_catalog* pCatalog)",
    ],
    "TaskSnapshot": [
        "xwork_task_snapshot* xworkTaskSnapshotRef(xwork_task_snapshot* pSnapshot)",
        "void xworkTaskSnapshotRelease(xwork_task_snapshot* pSnapshot)",
        "size_t xworkTaskSnapshotCount(const xwork_task_snapshot* pSnapshot)",
        "bool xworkTaskSnapshotTaskAt(const xwork_task_snapshot* pSnapshot, size_t iIndex, xwork_task_info* pInfo)",
        "bool xworkTaskSnapshotFind(const xwork_task_snapshot* pSnapshot, uint64_t uTaskId, xwork_task_info* pInfo)",
        "bool xworkTaskSnapshotStopRequested(const xwork_task_snapshot* pSnapshot, uint64_t uTaskId)",
    ],
    "EventSnapshot": [
        "xwork_event_snapshot* xworkEventSnapshotRef(xwork_event_snapshot* pSnapshot)",
        "void xworkEventSnapshotRelease(xwork_event_snapshot* pSnapshot)",
        "size_t xworkEventSnapshotCount(const xwork_event_snapshot* pSnapshot)",
        "bool xworkEventSnapshotAt(const xwork_event_snapshot* pSnapshot, size_t iIndex, xwork_event* pEvent)",
        "uint64_t xworkEventSnapshotNextCursor(const xwork_event_snapshot* pSnapshot)",
        "uint64_t xworkEventSnapshotLatestId(const xwork_event_snapshot* pSnapshot)",
        "uint64_t xworkEventSnapshotDroppedCount(const xwork_event_snapshot* pSnapshot)",
        "bool xworkEventSnapshotHistoryLost(const xwork_event_snapshot* pSnapshot)",
    ],
    "ScheduledTaskConfig": [
        "void xworkScheduledTaskConfigInit(xwork_scheduled_task_config* pConfig)",
    ],
    "TaskOutput": [
        "void xworkTaskOutputInit(xwork_task_output* pOutput)",
        "void xworkTaskOutputUnit(xwork_task_output* pOutput)",
    ],
    "TaskInfo": [
        "void xworkTaskInfoInit(xwork_task_info* pInfo)",
    ],
    "ProcessOptions": [
        "void xworkProcessOutputOptionsInit(xwork_process_output_options* Options)",
    ],
    "ProcessOutput": [
        "xwork_process_output* xworkProcessOutputCreate(const xwork_process_output_options* Options, xwork_error* Error)",
        "bool xworkProcessOutputWrite(xwork_process_output* Output, bool Stderr, const void* Bytes, size_t Size)",
        "void xworkProcessOutputFinish(xwork_process_output* Output)",
        "xvalue* xworkProcessOutputSnapshot(xwork_process_output* Output, bool IncludeText)",
        "xvalue* xworkProcessOutputPreview(xwork_process_output* Output, bool PreferStderr)",
        "void xworkProcessOutputDestroy(xwork_process_output* Output)",
        "bool xworkProcessOutputCollect(xroot Directory, uint64_t MaxBytes, uint64_t MaxAgeSeconds)",
    ],
    "ToolOutput": [
        "void xworkToolOutputInit(xwork_tool_output* pOutput)",
        "void xworkToolOutputUnit(xwork_tool_output* pOutput)",
        "bool xworkToolOutputSet(xwork_tool_output* pOutput, bool bSuccess, const char* sContent)",
        "bool xworkToolOutputSetImage(xwork_tool_output* pOutput, const unsigned char* pData, size_t iSize, const char* sMime)",
    ],
    "ArtifactStore": [
        "xwork_artifact_store* xworkArtifactStoreCreate(xroot Directory, xwork_error* pError)",
        "xwork_artifact_store* xworkArtifactStoreRef(xwork_artifact_store* Store)",
        "void xworkArtifactStoreRelease(xwork_artifact_store* Store)",
    ],
    "FileScope": [
        "xwork_file_scope* xworkFileScopeCreate(bool bAllowExternal)",
        "xwork_file_scope* xworkFileScopeRef(xwork_file_scope* pScope)",
        "void xworkFileScopeRelease(xwork_file_scope* pScope)",
        "void xworkFileScopeSetExternal(xwork_file_scope* pScope, bool bAllow)",
        "bool xworkFileScopeExternal(const xwork_file_scope* pScope)",
    ],
    "AgentDefinitionConfig": [
        "void xworkAgentDefinitionConfigInit(xwork_agent_definition_config* pConfig)",
    ],
    "AgentDefinition": [
        ("xwork_agent_definition* xworkAgentDefinitionCreate(const xwork_agent_definition_config* pConfig, xwork_error*"
         " pError)"),
        "xwork_agent_definition* xworkAgentDefinitionRef(xwork_agent_definition* pDefinition)",
        "void xworkAgentDefinitionRelease(xwork_agent_definition* pDefinition)",
    ],
    "AgentOptions": [
        "void xworkAgentOptionsInit(xwork_agent_options* pOptions)",
    ],
    "AgentConfig": [
        "void xworkAgentConfigInit(xwork_agent_config* pConfig)",
    ],
    "SubagentDefinitionConfig": [
        "void xworkSubagentDefinitionConfigInit(xwork_subagent_definition_config* pConfig)",
    ],
    "SubagentDefinitionInfo": [
        "void xworkSubagentDefinitionInfoInit(xwork_subagent_definition_info* pInfo)",
    ],
    "SubagentCatalog": [
        "xwork_subagent_catalog* xworkSubagentCatalogRef(xwork_subagent_catalog* pCatalog)",
        "void xworkSubagentCatalogRelease(xwork_subagent_catalog* pCatalog)",
        "uint64_t xworkSubagentCatalogGeneration(const xwork_subagent_catalog* pCatalog)",
        "size_t xworkSubagentCatalogCount(const xwork_subagent_catalog* pCatalog)",
        "bool xworkSubagentCatalogDefinitionAt(const xwork_subagent_catalog* pCatalog, size_t iIndex, xwork_subagent_definition_info* pInfo)",
    ],
    "McpStdioConfig": ["void xworkMcpStdioConfigInit(xwork_mcp_stdio_config* pConfig)"],
    "McpClient": [
        "xwork_mcp_client* xworkMcpClientCreate(const xwork_mcp_stdio_config* pConfig, xwork_error* pError)",
        "bool xworkMcpClientConnect(xwork_mcp_client* pClient, xwork_error* pError)",
        "bool xworkMcpClientRefreshTools(xwork_mcp_client* pClient, xwork_agent* pAgent, xwork_error* pError)",
        "xwork_result xworkMcpClientCallTool(xwork_mcp_client* pClient, const char* sRemoteToolName, const char* sArgumentsJson, xcancel* pCancel, uint64_t uDeadline, xwork_tool_output* pOutput, xwork_error* pError )",
        "bool xworkMcpClientGetInfo(const xwork_mcp_client* pClient, xwork_mcp_info* pInfo)",
        "void xworkMcpClientDestroy(xwork_mcp_client* pClient)",
    ],
    "McpServerConfig": ["void xworkMcpServerConfigInit(xwork_mcp_server_config* pConfig)"],
    "McpServerInfo": ["void xworkMcpServerInfoInit(xwork_mcp_server_info* pInfo)"],
    "ArtifactInfo": ["void xworkArtifactInfoInit(xwork_artifact_info* pInfo)"],
    "ArtifactChunk": [
        "void xworkArtifactChunkInit(xwork_artifact_chunk* pChunk)",
        "void xworkArtifactChunkUnit(xwork_artifact_chunk* pChunk)",
    ],
    "ToolRequestToken": [
        "void xworkToolRequestTokenInit(xwork_tool_request_token* Token)",
    ],
    "PermissionResourceWriter": [
        "bool xworkPermissionResourceWriterAdd(xwork_permission_resource_writer* pWriter, xwork_resource_kind eKind, xwork_resource_access uAccess, const char* sResource )",
    ],
    "ToolResultWriter": [
        "bool xworkToolResultWriterSetSuccess(xwork_tool_result_writer* pWriter, bool bSuccess)",
        "bool xworkToolResultWriterWrite(xwork_tool_result_writer* pWriter, const char* pText, size_t iLength)",
        "bool xworkToolResultWriterWriteText(xwork_tool_result_writer* pWriter, const char* sText)",
        "bool xworkToolResultWriterSetPreview(xwork_tool_result_writer* pWriter, const char* sText)",
        "bool xworkToolResultWriterMarkSkill(xwork_tool_result_writer* Writer, const char* Name, const char* Arguments)",
        "bool xworkToolResultWriterSetImage(xwork_tool_result_writer* pWriter, const unsigned char* pData, size_t iSize, const char* sMime)",
        "bool xworkToolResultWriterPrepareRequest(xwork_tool_result_writer* Writer, const xwork_tool_context* Context, const char* Scope, xwork_tool_request_token* Token, xwork_error* Error)",
        "bool xworkToolResultWriterSaveArtifact(xwork_tool_result_writer* Writer, const xwork_tool_context* Context, const char* Text, size_t Size, const char* MediaType, xwork_artifact_info* Info, xwork_error* Error)",
    ],
    "Executor": [
        "bool xworkExecutorBind(xwork_executor* pOut, xwork_agent* pAgent, xwork_error* pError)",
        "void xworkExecutorUnbind(xwork_executor* pExecutor)",
    ],
    "RunConfig": ["void xworkRunConfigInit(xwork_run_config* pConfig)"],
    "RunInfo": ["void xworkRunInfoInit(xwork_run_info* pInfo)"],
    "Run": [
        "xwork_run* xworkRunCreate(xwork_agent* pAgent, const xwork_run_config* pConfig, xwork_error* pError)",
        "xwork_run* xworkRunCreateWithUserMessage(xwork_agent* pAgent, const xwork_run_config* pConfig, const xllm_message* pUserMessage, xwork_error* pError)",
        "bool xworkRunStart(xwork_run* pRun, xwork_error* pError)",
        "xwork_result xworkRunWait(xwork_run* pRun, uint64_t uDeadline, xwork_run_result* pResult, xwork_error* pError)",
        "bool xworkRunCancel(xwork_run* pRun)",
        "bool xworkRunGetInfo(const xwork_run* pRun, xwork_run_info* pInfo)",
        "void xworkRunDestroy(xwork_run* pRun)",
    ],
    "RunResult": ["void xworkRunResultUnit(xwork_run_result* pResult)"],
    "RecoveryDecision": ["void xworkRecoveryDecisionInit(xwork_recovery_decision* pDecision)"],
    "ResumeOptions": ["void xworkResumeOptionsInit(xwork_resume_options* pOptions)"],
    "ReadOnlySubagentConfig": ["void xworkReadOnlySubagentConfigInit(xwork_readonly_subagent_config* pConfig)"],
    "RecoveryCallInfo": ["void xworkRecoveryCallInfoInit(xwork_recovery_call_info* pInfo)"],
    "RecoverySnapshot": [
        "xwork_recovery_snapshot* xworkRecoverySnapshotRef(xwork_recovery_snapshot* pSnapshot)",
        "void xworkRecoverySnapshotRelease(xwork_recovery_snapshot* pSnapshot)",
        "bool xworkRecoverySnapshotValidate(const xwork_recovery_snapshot* pSnapshot, const xwork_resume_options* pOptions, xwork_error* pError)",
        "size_t xworkRecoverySnapshotCount(const xwork_recovery_snapshot* pSnapshot)",
        ("bool xworkRecoverySnapshotAt(const xwork_recovery_snapshot* pSnapshot, size_t iIndex,"
         " xwork_recovery_call_info* pInfo)"),
    ],
    "ToolBatchPlan": [
        "xwork_tool_batch_plan* xworkToolBatchPlanRef(xwork_tool_batch_plan* pPlan)",
        "void xworkToolBatchPlanRelease(xwork_tool_batch_plan* pPlan)",
        "size_t xworkToolBatchPlanCount(const xwork_tool_batch_plan* pPlan)",
        "uint32_t xworkToolBatchPlanWaveCount(const xwork_tool_batch_plan* pPlan)",
        ("bool xworkToolBatchPlanItemAt(const xwork_tool_batch_plan* pPlan, size_t iIndex,"
         " xwork_tool_batch_item_info* pInfo)"),
    ],
    "ToolBatchItemInfo": ["void xworkToolBatchItemInfoInit(xwork_tool_batch_item_info* pInfo)"],
    "ToolConcurrencyConfig": [
        "void xworkToolConcurrencyConfigInit(xwork_tool_concurrency_config* pConfig)",
    ],
    "Agent": [
        "bool xworkAgentSetProcessOwner(xwork_agent* Agent, xwork_process_owner_acquire_fn Acquire,xwork_process_owner_release_fn Release, void* User,xwork_error* Error)",
        "bool xworkAgentRegisterTool(xwork_agent* pAgent, const xwork_tool_definition* pDefinition, xwork_error* pError)",
        "bool xworkAgentReplaceToolsBySource(xwork_agent* pAgent, const char* sSource, const xwork_tool_definition* pDefinitions, size_t iCount, size_t* piRemoved, xwork_error* pError)",
        ("xwork_agent* xworkAgentCreateWithRuntime(xwork_runtime* pRuntime, xwork_agent_definition* pDefinition, const"
         " xwork_agent_options* pOptions, xwork_error* pError )"),
        "xwork_agent* xworkAgentCreate(const xwork_agent_config* pConfig, xwork_error* pError)",
        "void xworkAgentDestroy(xwork_agent* pAgent)",
        "bool xworkAgentCancel(xwork_agent* pAgent)",
        "const char* xworkAgentWorkspaceRoot(const xwork_agent* pAgent)",
        "size_t xworkAgentToolCount(const xwork_agent* pAgent)",
        "bool xworkAgentSetFileScope(xwork_agent* pAgent, xwork_file_scope* pScope, xwork_error* pError)",
        "bool xworkAgentAllowExternalPaths(xwork_agent* pAgent, bool bAllow, xwork_error* pError)",
        ("bool xworkAgentMountDirectory(xwork_agent* pAgent, const char* sAlias, const char* sDirectory, xwork_error*"
         " pError)"),
        "uint64_t xworkAgentToolRegistryGeneration(const xwork_agent* pAgent)",
        "xwork_tool_catalog* xworkAgentToolCatalogSnapshot(xwork_agent* pAgent)",
        "bool xworkAgentToolAt(const xwork_agent* pAgent, size_t iIndex, xwork_tool_info* pInfo)",
        "bool xworkAgentAdoptRuntimeToolCatalog(xwork_agent* pAgent, xwork_error* pError)",
        "bool xworkAgentRegisterBuiltinReadOnlyTools(xwork_agent* pAgent, xwork_error* pError)",
        "bool xworkAgentRegisterBuiltinTools(xwork_agent* pAgent, xwork_error* pError)",
        "bool xworkAgentUnregisterTool(xwork_agent* pAgent, const char* sName, xwork_error* pError)",
        ("bool xworkAgentUnregisterToolsBySource(xwork_agent* pAgent, const char* sSource, size_t* piRemoved, xwork_error*"
         " pError )"),
        ("bool xworkAgentConfigureToolConcurrency(xwork_agent* pAgent, const xwork_tool_concurrency_config* pConfig,"
         " xwork_error* pError)"),
        "bool xworkAgentRunBegin(xwork_agent* pAgent, xwork_error* pError)",
        "void xworkAgentRunEnd(xwork_agent* pAgent)",
        ("xwork_tool_batch_plan* xworkAgentPlanToolBatch(xwork_agent* pAgent, const xllm_tool_call* pCalls,"
         " size_t iCallCount, const xwork_executor_ctx* pContext, xwork_error* pError)"),
        "xwork_subagent_catalog* xworkAgentSubagentCatalogSnapshot(xwork_agent* pAgent)",
        "bool xworkAgentReplaceSubagentDefinitions(xwork_agent* pAgent, const xwork_subagent_definition_config* pDefinitions, size_t iCount, xwork_error* pError)",
        "bool xworkAgentRegisterSubagentType(xwork_agent* pAgent, const xwork_subagent_type* pType, xwork_error* pError)",
        "bool xworkAgentUnregisterSubagentType(xwork_agent* pAgent, const char* sName, xwork_error* pError)",
        "size_t xworkAgentSubagentTypeCount(const xwork_agent* pAgent)",
        "bool xworkAgentSetMcpServers(xwork_agent* pAgent, const char* const* psServerIds, size_t iCount, xwork_error* pError)",
        "bool xworkAgentRegisterMcpDiscoveryTools(xwork_agent* pAgent, xwork_error* pError)",
        "bool xworkAgentMcpSelection(xwork_agent *Agent, const char *Wire, xwork_mcp_selection *Selection)",
        "bool xworkAgentFindMcpSelection(xwork_agent *Agent, const char *Server, const char *Remote, xwork_mcp_selection *Selection)",
        ("bool xworkAgentRestoreMcpTool(xwork_agent *Agent, const xwork_mcp_selection *Selection,"
         " xwork_tool_effects AllowedEffects, size_t MaxSchemaBytes, const xcancel *Cancel, uint64_t Deadline, xwork_error *Error)"),
        "bool xworkAgentLoadMcpTool(xwork_agent* pAgent, const char* sServerId, const char* sRemoteToolName, xwork_error* pError)",
        "size_t xworkAgentTakeTaskNotices(xwork_agent* pAgent, xwork_task_notice* pNotices, size_t iCapacity)",
        "xwork_result xworkAgentRun(xwork_agent* pAgent, const char* sPrompt, xwork_run_result* pResult, xwork_error* pError)",
        "xwork_result xworkAgentResume(xwork_agent* pAgent, xwork_run_result* pResult, xwork_error* pError)",
        "xwork_result xworkAgentResumeWithOptions(xwork_agent* pAgent, const xwork_resume_options* pOptions, xwork_run_result* pResult, xwork_error* pError)",
        "bool xworkAgentFinishInterrupted(xwork_agent* pAgent, uint64_t uExpectedSequence, uint64_t* pFinishedSequence, xwork_error* pError)",
        "xwork_result xworkAgentCompact(xwork_agent* pAgent, xwork_error* pError)",
        "bool xworkAgentWaitRecovery(xwork_agent* pAgent, const char* sStage, xwork_error* pError, uint32_t uAttempt)",
        "xwork_result xworkAgentRunReadOnlySubagent(xwork_agent* pParent, const xwork_readonly_subagent_config* pConfig, const char* sTask, xwork_run_result* pResult, xwork_error* pError )",
        "xwork_recovery_snapshot* xworkAgentRecoverySnapshot(xwork_agent* pAgent, xwork_error* pError)",
        "bool xworkTaskWatchdog(xwork_agent* pAgent, xwork_watchdog_digest* pDigest)",
    ],
}

CALLBACKS = {
    "xwork_executor_execute_batch_fn": (
        "typedef bool (*xwork_executor_execute_batch_fn)(void* pUserData, const xllm_tool_call* pCalls, "
        "size_t iCallCount, const xwork_executor_ctx* pCtx, xwork_executor_result* pResults);"),
    "xwork_executor_batch_results_unit_fn": (
        "typedef void (*xwork_executor_batch_results_unit_fn)(void* pUserData, xwork_executor_result* "
        "pResults, size_t iResultCount);"),
    "xwork_skill_allow_fn": (
        "typedef bool (*xwork_skill_allow_fn)(void *Data, const xwork_skill_selection *Selection, "
        "xwork_skill_requirement Requirement, const char *Name);"),
    "xwork_skill_read_fn": (
        "typedef bool (*xwork_skill_read_fn)(void *Data, const xwork_skill_selection *Selection, const "
        "char *Path, size_t Limit, void **Buffer, size_t *Bytes);"),
    "xwork_tool_execute_fn": (
        "typedef xwork_result (*xwork_tool_execute_fn)( void* pUserData, const xwork_tool_context* "
        "pContext, const char* sArgumentsJson, xwork_tool_output* pOutput, xwork_error* pError );"),
    "xwork_tool_describe_permissions_fn": (
        "typedef xwork_result (*xwork_tool_describe_permissions_fn)( void* pUserData, const "
        "xwork_tool_context* pContext, const char* sArgumentsJson, xwork_permission_resource_writer* "
        "pWriter, xwork_error* pError );"),
    "xwork_tool_execute_v2_fn": (
        "typedef xwork_result (*xwork_tool_execute_v2_fn)( void* pUserData, const xwork_tool_context* "
        "pContext, const char* sArgumentsJson, xwork_tool_result_writer* pWriter, xwork_error* pError "
        ");"),
    "xwork_tool_owner_retain_fn": (
        "typedef bool (*xwork_tool_owner_retain_fn)(void* pUserData);"),
    "xwork_tool_owner_release_fn": (
        "typedef void (*xwork_tool_owner_release_fn)(void* pUserData);"),
    "xwork_event_fn": (
        "typedef bool (*xwork_event_fn)(void* pUserData, const xwork_event* pEvent);"),
    "xwork_approval_fn": (
        "typedef bool (*xwork_approval_fn)( void* pUserData, const char* sToolName, xwork_tool_effects "
        "uEffects, const char* sArgumentsJson );"),
    "xwork_permission_fn": (
        "typedef xwork_permission_decision (*xwork_permission_fn)( void* pUserData, const "
        "xwork_permission_request* pRequest );"),
    "xwork_hook_fn": (
        "typedef xwork_hook_action (*xwork_hook_fn)(void* pUserData, const xwork_hook_event* pEvent);"),
    "xwork_model_acquire_fn": (
        "typedef bool (*xwork_model_acquire_fn)(void* pUserData, const xwork_model_attempt* pAttempt, "
        "xwork_model_route* pRoute, xllm_error* pError);"),
    "xwork_agent_owner_retain_fn": (
        "typedef bool (*xwork_agent_owner_retain_fn)(void* pUserData);"),
    "xwork_agent_owner_release_fn": (
        "typedef void (*xwork_agent_owner_release_fn)(void* pUserData);"),
    "xwork_agent_extension_fn": (
        "typedef xwork_result "
        "(*xwork_agent_extension_fn)(void*,xwork_agent_extension_context*,xwork_error*);"),
    "xwork_process_owner_acquire_fn": (
        "typedef bool (*xwork_process_owner_acquire_fn)(void* User,void** Lease);"),
    "xwork_process_owner_release_fn": (
        "typedef void (*xwork_process_owner_release_fn)(void* User,void* Lease);"),
    "xwork_mcp_authorization_fn": (
        "typedef bool (*xwork_mcp_authorization_fn)(void* pData, const char* sServerId, const char* "
        "sEndpoint, bool bRefresh, xcancel* pCancel, uint64_t uDeadline, char* sHeader, size_t "
        "iCapacity, xwork_error* pError);"),
}


RECORDS = {
    "xwork_executor": (
        "bool (*pListTools)(void* pUserData, xllm_request* pRequest);"
        "bool (*pExecute)(void* pUserData, const xllm_tool_call* pCall,\n        const xwork_executor_ctx* pCtx, xwork_executor_result* pResult);"
        "void* pUserData;uint32_t uAbiVersion;uint32_t uStructSize;uint32_t uReserved[2];"
        "xwork_executor_execute_batch_fn pExecuteBatch;"
        "xwork_executor_batch_results_unit_fn pBatchResultsUnit"),
    "xwork_permission_request": (
        "uint64_t uRequestId;uint64_t uAgentId;uint64_t uRunId;uint64_t uCatalogGeneration;"
        "const char* sToolName;const char* sToolCallId;xwork_tool_effects uEffects;"
        "xwork_risk_level eRisk;const xwork_permission_resource* pResources;size_t iResourceCount;"
        "const char* sArgumentsJson;const char* sWorkspaceRoot;uint64_t uAgentTurn;xcancel* pCancel;"
        "uint64_t uDeadline"),
    "xwork_hook_event": (
        "xwork_hook_phase ePhase;uint64_t uAgentTurn;const char* sToolName;xwork_tool_effects uEffects;"
        "const char* sArgumentsJson;const char* sOutput;bool bSuccess"),
    "xwork_model_message_view": (
        "xllm_role eRole;const char* sContent;size_t iToolCallCount;size_t iPartCount;uint64_t uTokens"),
    "xwork_model_tool_view": (
        "const char* sName;const char* sDescription;const char* sParametersJson;bool bStrict"),
    "xwork_model_view": (
        "const xwork_model_message_view* pMessages;size_t iMessageCount;"
        "const xwork_model_tool_view* pTools;size_t iToolCount;const char* sModel;"
        "const char* sReasoningEffort;const char* sNamedTool;xllm_tool_choice eToolChoice;"
        "uint32_t uMaxOutputTokens;uint64_t uDemandTokens;uint64_t uToolTokens;"
        "uint64_t uWindowGeneration;uint64_t uRequestConditions"),
    "xwork_model_failure": (
        "xwork_model_retry_mode eMode;uint32_t uMinimumDelayMs;uint32_t uStreamRetryLimit;char sCategory[64]"),
    "xwork_agent_extension_context": (
        "xwork_agent_extension_phase ePhase;xwork_agent* pAgent;xwork_agent* pParent;"
        "const xllm_session_snapshot* pParentSnapshot;char** psDelegationPrompt;"
        "const char* sDefinitionId;xllm_session* pSession;xcancel* pCancel;uint64_t uDeadline;"
        "const xwork_hook_event* pToolEvent;xwork_tool_output* pToolOutput;bool bResume;void* pRunData;"
        "xwork_result eRunResult;const xwork_error* pRunError;const xwork_tool_catalog* pDelegationTools;"
        "const void* pDelegationToolOwner;bool bOverrideDelegationApproval;"
        "xwork_approval_mode eDelegationApproval;const char* sRecoveryStage;"
        "const xwork_error* pRecoveryError;uint32_t uRecoveryAttempt;bool bRecoverySafe;"
        "bool bRecoveryHandled;bool bRecoveryWaiting;uint32_t uRecoveryDelayMs;bool bRecoveryNeedsChange;"
        "bool bRecoveryProbe;bool bRecoveryReady;uint64_t uRecoveryRevision"),
    "xwork_result_limits": (
        "size_t BatchBytes;size_t MaxBytes;size_t ReadBytes;size_t SearchBytes;size_t ProcessBytes;"
        "size_t MutationBytes;size_t AgentBytes;size_t OtherBytes"),
    "xwork_model_attempt": (
        "xwork_agent* pAgent;xwork_model_purpose ePurpose;uint64_t uAgentId;xwork_model_attempt_kind eKind;"
        "const char* sModel;const char* sReasoningEffort;uint32_t uMaxOutputTokens;uint64_t uEstimatedInputTokens;"
        "xcancel* pCancel;uint64_t uDeadline"),
    "xwork_model_route": (
        "xllm_client* pClient;const xllm_header* pHeaders;size_t iHeaderCount;const char* sReplayIdentity;"
        "size_t iMaxRequestBodyBytes;bool bAllowOptionalControls;bool bRequireStrictTools;xcancel* pCancel;"
        "const char* sModel;const char* sReasoningEffort;uint32_t uOutputLimit;bool bHasTemperature;"
        "double fTemperature;bool bHasTopP;double fTopP;const char* sExtraBodyJson;bool bDisableParallel;"
        "bool bDisableTools;xllm_tool_choice eToolChoice;const char* sNamedTool;"
        "bool (*IncludeTool)(void* pLease, const char* sName);"
        "xwork_model_admission (*Admit)(void* pLease, const xwork_model_view* pView, xllm_error* pError);"
        "void (*OnFailure)(void* pLease, const xllm_error* pError, bool bExchanged,\n        xwork_model_failure* pFailure);"
        "void* pLease;"
        "void (*Release)(void* pLease, xllm_result eResult, const xllm_usage* pUsage,\n        uint64_t uEstimatedOutputTokens, const xllm_error* pError)"),
    "xwork_executor_ctx": (
        "xcancel* pCancel;uint64_t uDeadline;uint64_t uRound;uint64_t uTurn;uint32_t uReserved[4]"),
    "xwork_executor_result": (
        "char* sContent;bool bSuccess;const unsigned char* pImageBytes;size_t iImageSize;const char* sImageMime;"
        "uint32_t uFlags;uint32_t uReserved"),
    "xwork_tool_request_token": "uint32_t uSize;uint32_t uAbiVersion;char sId[33];int64_t iCreatedAt;bool bPersistent;bool bRecovered",
    "xwork_tool_context": (
        "xwork_agent* pAgent;const char* sWorkspaceRoot;const char* sToolName;const char* sToolCallId;"
        "xwork_tool_effects uEffects;uint64_t uAgentTurn;uint64_t uAgentId;uint64_t uRunId;"
        "uint64_t uCatalogGeneration;xcancel* pCancel;uint64_t uDeadline;char sExecutionId[65];bool bDurableCall;"
        "size_t iInlineBytes;struct xwork_retention* pRetention"),
    "xwork_tool_definition": (
        "const char* sName;const char* sDescription;const char* sParametersJson;bool bStrict;"
        "xwork_tool_effects uEffects;xwork_tool_execute_fn OnExecute;void* pUserData;const char* sSource;"
        "xwork_tool_describe_permissions_fn OnDescribePermissions;xwork_tool_execute_v2_fn OnExecuteV2;"
        "size_t iMaxResultBytes;xwork_tool_owner_retain_fn OnOwnerRetain;xwork_tool_owner_release_fn OnOwnerRelease;"
        "bool bParallelSafe;const char* sSerialGroup;uint64_t uImplementationVersion"),
    "xwork_run_config": "uint32_t uSize;uint32_t uAbiVersion;const char* sPrompt;bool bResume;xcancel* pCancel;uint64_t uDeadline;xwork_event_fn OnEvent;void* pEventUserData;const xwork_resume_options* pResumeOptions",
    "xwork_run_info": "uint32_t uSize;uint32_t uAbiVersion;uint64_t uRunId;xwork_run_state eState;xwork_result eResult;uint64_t uCreatedUs;uint64_t uStartedUs;uint64_t uEndedUs;bool bResume",
    "xwork_mcp_stdio_config": "const char* sServerName;const char* sProgram;const char* const* psArguments;size_t iArgumentCount;const char* sWorkingDirectory;const char* sProtocolVersion;uint32_t uStartupTimeoutMs;uint32_t uRequestTimeoutMs;size_t iMaxMessageBytes;size_t iMaxTools;xwork_tool_effects uDefaultToolEffects;bool bTrustReadOnlyAnnotations;xcancel* pCancel;uint64_t uDeadline",
    "xwork_mcp_info": "const char* sServerName;const char* sProtocolVersion;const char* sToolSource;size_t iToolCount;uint64_t uRequestsCompleted;bool bConnected;bool bServerSupportsToolListChanges",
    "xwork_skill_strings": "const char *const *Items;size_t Count",
    "xwork_skill_info": "const char *Name, *Description, *Version, *License, *Compatibility;const char *ArgumentHint;const char *Digest;bool AutoInvoke, UserInvocable;xwork_skill_strings Tools, Mcp, Permissions, Arguments;xwork_skill_strings Scripts, Templates, Assets;bool AutoResources;size_t BodyBytes",
    "xwork_skill_source": "const char *Id, *Origin, *Directory, *Text;size_t Bytes;int32_t Priority",
    "xwork_skill_selection": "const char *Id, *Origin, *Directory;xwork_skill_info Info",
    "xwork_skill_access": "void *Data;xwork_skill_allow_fn OnAllow;xwork_skill_read_fn OnRead;bool UserSelected",
    "xwork_mcp_selection": "char Server[97];char Remote[257];char Wire[129];char Definition[65]",
    "xwork_mcp_server_info": "uint32_t uSize;uint32_t uAbiVersion;const char* sServerId;const char* sSummary;const char* sProtocolVersion;const char* sToolSource;xwork_mcp_server_state eState;uint64_t uSchemaGeneration;uint64_t uSchemaExpiresUs;size_t iDiscoveredToolCount;uint64_t uRequestsCompleted;bool bEnabled;bool bConnected;bool bToolsDiscovered;bool bServerSupportsToolListChanges;xwork_mcp_transport eTransport;const char* sEndpoint",
    "xwork_mcp_server_config": "uint32_t uSize;uint32_t uAbiVersion;const char* sServerId;const char* sSummary;const char* sProgram;const char* const* psArguments;size_t iArgumentCount;const char* sWorkingDirectory;const xwork_mcp_environment* pEnvironment;size_t iEnvironmentCount;bool bInheritEnvironment;const char* sProtocolVersion;uint32_t uStartupTimeoutMs;uint32_t uRequestTimeoutMs;size_t iMaxMessageBytes;size_t iMaxTools;xwork_tool_effects uDefaultToolEffects;bool bTrustReadOnlyAnnotations;const char* const* psAllowedTools;size_t iAllowedToolCount;const char* const* psDeniedTools;size_t iDeniedToolCount;bool bEnabled;bool bAutoReconnect;xcancel* pCancel;uint64_t uDeadline;xwork_mcp_transport eTransport;const char* sEndpoint;const xwork_mcp_http_header* pHttpHeaders;size_t iHttpHeaderCount",
    "xwork_mcp_environment": "const char* sName;const char* sValue",
    "xwork_mcp_http_header": "const char* sName;const char* sValue",
    "xwork_artifact_info": "uint32_t uSize;uint32_t uAbiVersion;uint64_t uArtifactId;xwork_artifact_kind eKind;int64_t iCreatedAtUs;uint64_t uAgentId;uint64_t uRunId;uint64_t uTaskId;const char* sSource;const char* sPath;const char* sMediaType;uint64_t uSizeBytes;char sSha256[65]",
    "xwork_artifact_chunk": "uint32_t uSize;uint32_t uAbiVersion;unsigned char* pData;size_t iSize;uint64_t uOffset;uint64_t uTotalSize;bool bEof",
    "xwork_task_notice": "uint64_t uTaskId;xwork_task_kind eKind;int32_t iExitCode;bool bExitedCleanly;const char* sNotify;const char* sPreview",
    "xwork_recovery_decision": (
        "uint32_t uSize;uint32_t uAbiVersion;const char* sToolCallId;char sExecutionId[65];"
        "xwork_recovery_action eAction"),
    "xwork_resume_options": (
        "uint32_t uSize;uint32_t uAbiVersion;const xwork_recovery_decision* pDecisions;size_t iDecisionCount;"
        "char sStoppedBatch[65]"),
    "xwork_run_result": (
        "char* sFinalText;uint64_t uAgentTurns;uint64_t uModelCalls;uint64_t uModelRetries;"
        "uint64_t uStreamRetries;uint64_t uToolCalls;"
        "uint64_t uCompactions;uint64_t uRejectedCompactionSummaries;uint32_t uAgentDepth;uint64_t uDelegationId;"
        "xllm_usage tLastUsage;xllm_session_stats tFinalSessionStats;char sStoppedBatch[65]"),
    "xwork_readonly_subagent_config": "const char* sSystemPrompt;xwork_permission_fn OnPermission;void* pPermissionUserData;xwork_event_fn OnEvent;void* pEventUserData;uint64_t uParentAgentTurn;uint32_t uTimeoutMs;uint32_t uMaxAgentTurns;uint32_t uMaxOutputTokens;size_t iMaxFinalBytes",
    "xwork_recovery_call_info": (
        "uint32_t uSize;uint32_t uAbiVersion;uint64_t uTurn;uint64_t uCatalogGeneration;const char* sToolCallId;"
        "const char* sToolName;const char* sArgumentsJson;xwork_tool_effects uEffects;bool bToolAvailable;"
        "bool bAutomaticRetrySafe;uint64_t uAssistantSequence;uint64_t uIssuedWindow;char sExecutionId[65];"
        "bool bResultSaved"),
    "xwork_subagent_definition_config": "uint32_t uSize;uint32_t uAbiVersion;const char* sName;const char* sDescription;const char* sSystemPrompt;const char* const* psTools;size_t iToolCount;const char* const* psSkills;size_t iSkillCount;const char* sModel;const char* sReasoningEffort;uint64_t uContextWindowTokens;uint64_t uMaxInputTokens;uint32_t uMaxTurns;uint32_t uTimeoutMs;uint32_t uMaxOutputTokens;size_t iMaxFinalBytes;xwork_tool_effects uAllowedEffects;uint32_t uMaxDepth;bool bReadOnly;bool bAllowBackground;bool bAllowDelegation;bool bExplicitTools;bool bRequireVerificationAfterWrite",
    "xwork_subagent_definition_info": "uint32_t uSize;uint32_t uAbiVersion;uint64_t uCatalogGeneration;const char* sName;const char* sDescription;const char* sSystemPrompt;const char* const* psTools;size_t iToolCount;const char* const* psSkills;size_t iSkillCount;const char* sModel;const char* sReasoningEffort;uint64_t uContextWindowTokens;uint64_t uMaxInputTokens;uint32_t uMaxTurns;uint32_t uTimeoutMs;uint32_t uMaxOutputTokens;size_t iMaxFinalBytes;xwork_tool_effects uAllowedEffects;uint32_t uMaxDepth;bool bReadOnly;bool bAllowBackground;bool bAllowDelegation",
    "xwork_subagent_type": "const char* sName;const char* sDescription;const char* sSystemPrompt;const char* const* psTools;size_t iToolCount;const char* sModel;uint32_t uMaxTurns;uint32_t uTimeoutMs;uint32_t uMaxOutputTokens;size_t iMaxFinalBytes;bool bReadOnly",
    "xwork_tool_batch_item_info": (
        "uint32_t uSize;uint32_t uAbiVersion;size_t iSequence;uint32_t uWave;size_t iInlineBytes;"
        "const char* sToolName;xwork_tool_effects uEffects;bool bParallelSafe;const char* sSerialGroup;"
        "const xwork_permission_resource* pResources;size_t iResourceCount"),
    "xwork_permission_resource": "xwork_resource_kind eKind;xwork_resource_access uAccess;const char* sResource",
    "xwork_agent_definition_config":
        (
        "uint32_t uSize;uint32_t uAbiVersion;const char* sId;const char* sSystemPrompt;const char* sModel;"
        "const char* sReasoningEffort;xwork_approval_mode eApprovalMode;xwork_eol_policy eEolPolicy;"
        "uint32_t uCommandTimeoutMs;uint32_t uMaxAgentTurns;uint32_t uRepeatedToolBatchLimit;"
        "uint32_t uConsecutiveFailureLimit;uint32_t uMaxManagedTasks;uint32_t uCompletionVerificationRetries;"
        "bool bAsyncCompaction;uint32_t uCompactionQualityRetries;uint32_t uModelRetries;"
        "xwork_result_limits ResultLimits;xwork_process_limits ProcessLimits;xwork_read_recovery ReadRecovery;"
        "size_t iMaxCapturedCommandBytes;bool bRegisterBuiltinTools;bool bAutoSaveSession;bool bAllowArtifactWrites;"
        "bool bRequireVerificationAfterWrite;bool bInjectSystemPrompt;uint32_t uMaxParallelTools;"
        "uint32_t uMaxSubagentDepth;uint32_t uMaxConcurrentSubagents"),
    "xwork_agent_config":
        (
        "xllm_client* pClient;xllm_session* pSession;const char* sWorkspaceRoot;const char* sExecutionScope;"
        "const char* sSystemPrompt;const char* sSessionPath;const char* sArtifactDirectory;const char* sModel;"
        "const char* sReasoningEffort;xcancel* pCancel;uint64_t uDeadline;xwork_approval_mode eApprovalMode;"
        "xwork_approval_fn OnApproval;void* pApprovalUserData;xwork_permission_fn OnPermission;"
        "void* pPermissionUserData;xwork_hook_fn OnHook;void* pHookUserData;xwork_eol_policy eEolPolicy;"
        "xwork_event_fn OnEvent;void* pEventUserData;xwork_model_acquire_fn OnAcquireModel;void* pModelUserData;"
        "xwork_agent_extension_fn OnExtension;void* pExtensionUserData;uint32_t uCommandTimeoutMs;"
        "uint32_t uMaxAgentTurns;uint32_t uRepeatedToolBatchLimit;uint32_t uConsecutiveFailureLimit;"
        "uint32_t uMaxManagedProcesses;uint32_t uCompletionVerificationRetries;bool bAsyncCompaction;"
        "uint32_t uCompactionQualityRetries;uint32_t uModelRetries;xwork_result_limits ResultLimits;"
        "xwork_process_limits ProcessLimits;xwork_read_recovery ReadRecovery;size_t iMaxCapturedCommandBytes;"
        "bool bRegisterBuiltinTools;bool bAutoSaveSession;bool bAllowArtifactWrites;"
        "bool bRequireVerificationAfterWrite;bool bInjectSystemPrompt;uint32_t uMaxParallelTools;"
        "uint32_t uMaxSubagentDepth;uint32_t uMaxConcurrentSubagents;void* pOwnerUserData;"
        "xwork_agent_owner_retain_fn OnOwnerRetain;xwork_agent_owner_release_fn OnOwnerRelease;"
        "xwork_artifact_store* pArtifactStore"),
    "xwork_agent_options":
        (
        "uint32_t uSize;uint32_t uAbiVersion;xllm_client* pClient;xllm_session* pSession;const char* sWorkspaceRoot;"
        "const char* sExecutionScope;const char* sSessionPath;const char* sArtifactDirectory;xcancel* pCancel;"
        "uint64_t uDeadline;xwork_approval_fn OnApproval;void* pApprovalUserData;xwork_permission_fn OnPermission;"
        "void* pPermissionUserData;xwork_hook_fn OnHook;void* pHookUserData;xwork_event_fn OnEvent;"
        "void* pEventUserData;xwork_model_acquire_fn OnAcquireModel;void* pModelUserData;"
        "xwork_agent_extension_fn OnExtension;void* pExtensionUserData;void* pOwnerUserData;"
        "xwork_agent_owner_retain_fn OnOwnerRetain;xwork_agent_owner_release_fn OnOwnerRelease;"
        "xwork_artifact_store* pArtifactStore"),
    "xwork_tool_concurrency_config":
        "uint32_t uSize;uint32_t uAbiVersion;const char* sToolName;bool bParallelSafe;const char* sSerialGroup;",
    "xwork_tool_info":
        (
        "const char* sName;const char* sDescription;const char* sParametersJson;const char* sSource;bool bStrict;"
        "xwork_tool_effects uEffects;uint64_t uCatalogGeneration;bool bDescribesPermissions;bool bUsesResultWriter;"
        "size_t iMaxResultBytes;bool bParallelSafe;const char* sSerialGroup;uint64_t uImplementationVersion"),
    "xwork_watchdog_digest":
        "bool bShouldWake;uint64_t uNextWakeMs;size_t iRunningTasks;size_t iStalledTasks;"
        "size_t iUncollectedNotices;",
    "xwork_tool_output":
        (
        "char* sContent;bool bSuccess;unsigned char* pImageBytes;size_t iImageSize;char sImageMime[32];"
        "xllm_session_result_ref tSource;bool bRefreshSource;bool bFullSource;bool bUnchanged"),
    "xwork_process_limits":
        (
        "size_t PreviewBytes;uint64_t CaptureBytes, StoreBytes, MaxAgeSeconds;bool DisableAutoSave, DisableFolding"),
    "xwork_read_recovery":
        "const char *GlobalAlias, *ProjectAlias, *Index, *LegacyPath;",
    "xwork_process_output_options":
        "uint32_t Size;xroot Directory;const char* StdoutPath;const char* StderrPath;size_t InlineBytes;uint64_t MaxBytes;bool FilesFromStart;bool MergeStderr;"
        "uint64_t StoreBytes;uint64_t MaxAgeSeconds;bool FoldWarnings;bool DisableAutoSave;",
    "xwork_runtime_config":
        "uint32_t uSize;uint32_t uAbiVersion;uint32_t uMaxTasks;uint32_t uMaxCatalogTools;"
        "size_t iMaxRetainedTaskBytes;uint32_t uMaxSchedules;uint32_t uMaxArtifacts;uint32_t uMaxEvents;"
        "size_t iMaxRetainedEventBytes;size_t iMaxEventTextBytes;",
    "xwork_error":
        "xwork_error_code eCode;char sMessage[1024];xllm_error tModelError;uint32_t uHttpStatus;",
    "xwork_task_info":
        "uint32_t uSize;uint32_t uAbiVersion;uint64_t uTaskId;uint64_t uOwnerAgentId;uint64_t uOwnerRunId;"
        "uint64_t uParentTaskId;xwork_task_kind eKind;xwork_task_state eState;uint64_t uRevision;"
        "int64_t iCreatedAtUs;int64_t iStartedAtUs;int64_t iEndedAtUs;int64_t iScheduledAtUs;"
        "bool bExitStatusValid;int32_t iExitCode;int32_t iExitSignal;int32_t iStopReason;"
        "bool bNoticeTaken;const char* sOwnerSession;const char* sLabel;const char* sNotify;"
        "const char* sScheduleId;uint64_t uScheduleGeneration;",
    "xwork_scheduled_task_config":
        "uint32_t uSize;uint32_t uAbiVersion;uint64_t uOwnerAgentId;uint64_t uOwnerRunId;"
        "uint64_t uParentTaskId;const char* sOwnerSession;const char* sLabel;const char* sNotify;"
        "int64_t iScheduledAtUs;const char* sScheduleId;uint64_t uScheduleGeneration;",
    "xwork_task_event":
        "uint64_t uTaskId;uint64_t uRevision;xwork_task_event_kind eKind;xwork_task_state eState;"
        "int64_t iTimestampUs;",
    "xwork_schedule_config":
        "uint32_t uSize;uint32_t uAbiVersion;const char* sScheduleId;const char* sLabel;const char*"
        " sNotify;const char* sOwnerSession;const char* sAgentProfile;const char* sInput;uint64_t"
        " uOwnerAgentId;uint64_t uOwnerRunId;uint64_t uParentTaskId;xwork_schedule_frequency"
        " eFrequency;uint32_t uInterval;int64_t iStartAtUs;uint8_t uWeekdayMask;"
        "xwork_schedule_timezone eTimezone;int32_t iUtcOffsetSeconds;xwork_schedule_fold_policy"
        " eFoldPolicy;xwork_schedule_misfire_policy eMisfirePolicy;uint32_t uMisfireGraceSeconds;"
        "uint32_t uMaxCatchUp;xwork_schedule_overlap_policy eOverlapPolicy;uint32_t uMaxConcurrentRuns;"
        "bool bEnabled;",
    "xwork_schedule_info":
        "uint32_t uSize;uint32_t uAbiVersion;xwork_schedule_config tConfig;uint64_t uGeneration;"
        "int64_t iNextOccurrenceAtUs;int64_t iLastClaimedAtUs;uint64_t uClaimCount;uint64_t"
        " uMisfireCount;size_t iActiveRuns;",
    "xwork_schedule_claim":
        "uint32_t uSize;uint32_t uAbiVersion;uint64_t uTaskId;uint64_t uScheduleGeneration;int64_t"
        " iOccurrenceAtUs;const char* sScheduleId;const char* sLabel;const char* sAgentProfile;const"
        " char* sInput;",
    "xwork_task_output":
        "unsigned char* pStdout;size_t iStdoutSize;uint64_t uStdoutStart;uint64_t uStdoutNext;"
        "bool bStdoutDropped;unsigned char* pStderr;size_t iStderrSize;uint64_t uStderrStart;"
        "uint64_t uStderrNext;bool bStderrDropped;char* sResult;size_t iResultSize;uint64_t uResultStart;"
        "uint64_t uResultNext;bool bResultDropped;bool bComplete;",
    "xwork_event":
        (
        "xwork_event_kind eKind;uint64_t uAgentTurn;uint32_t uAgentDepth;uint64_t uDelegationId;"
        "uint64_t uParentAgentTurn;const char* sText;size_t iTextLength;const char* sToolName;const char* sToolCallId;"
        "const char* sArtifactPath;const char* sModel;const char* sProviderRequestId;const char* sProviderCode;"
        "const char* sProviderMessage;const char* sFinishReason;const char* sRequestFingerprint;size_t iMessageCount;"
        "size_t iToolDefinitionCount;size_t iResponseToolCallCount;uint32_t uMaxOutputTokens;uint32_t uHttpStatus;"
        "xllm_error_code eModelErrorCode;bool bSuccess;uint32_t uCompactionAttempt;"
        "xllm_compaction_quality tCompactionQuality;xllm_usage tUsage;xllm_diagnostics tDiagnostics;"
        "xllm_session_stats tSessionStats;uint64_t uParentRunId;uint32_t uSchemaVersion;uint64_t uEventId;"
        "int64_t iOccurredAtUs;uint64_t uAgentId;uint64_t uRunId;uint64_t uTaskId;uint64_t uArtifactId;"
        "xwork_tool_effects uEffects;bool bEffectApplied;bool bTextTruncated;bool bMetadataTruncated;"
        "size_t iOriginalTextLength;uint32_t eTaskEvent;uint32_t eTaskKind;uint32_t eTaskState;uint64_t uTaskRevision;"
        "uint32_t eRecoveryAction;bool bRecoveryAutomatic;bool bRecoveryUncertain;uint64_t uUserMessageSequence;"
        "char sExecutionId[65];bool bResultSaved;bool bRestored"),
}


def observed_factory(bound, token, reuse=False):
    native = "xl6WorkObserveBoundAgent" if bound else "xl6WorkObserveAgent"
    method = "openObservedWithRuntime" if bound else "openObserved"
    if reuse:
        native = "xl6WorkBoundWithCallbacks" if bound else "xl6WorkAgentWithCallbacks"
        method = "openWithRuntimeCallbacks" if bound else "openWithCallbacks"
    head = ("Runtime runtime, AgentDefinition definition, AgentOptions options" if bound
            else "AgentConfig config")
    args = [head, "sessions.Session session", "WorkError issue"]
    callback = (5 if bound else 3) + int(token)
    output = (12 if bound else 10) - 2 * int(reuse)
    if token:
        args.append("CancellationToken token")
        native += "Token" if reuse else "WithToken"
    args.append("AgentCallbacks callbacks" if reuse else "AgentObserver observe")
    fields = [("workspace", "string workspace"), ("sessionPath", "string? sessionPath=null"),
              ("artifacts", "string? artifactDirectory=null")]
    pack = "XL6WorkAgentPaths" if bound else "XL6WorkAgentText"
    if not bound:
        fields.insert(1, ("prompt", "string? systemPrompt=null"))
        fields.extend([("model", "string? model=null"), ("effort", "string? reasoningEffort=null")])
    spec = [f'static extern "{native}" @no_raise',
            '@c_const(2) @c_control(3)' if bound else '@c_const(0) @c_control(1)']
    if not token:
        spec.append(f'@c_null({output-1},"xvalue*")')
    if not reuse:
        spec.append(f'@c_owned_callback({callback},-1,"XL6SessionCallbackOwner",0)')
    packed = callback + (1 if reuse else 3)
    spec.append(f'@c_pack({packed},"{pack}",{callback+1},{len(fields)})')
    for i, (name, parameter) in enumerate(fields, callback + 1):
        spec.append(f'@c_pack_field({packed},"{name}",{i},"c_string")')
        args.append(parameter)
    args.extend(["xllm.Client? modelClient=null", "ArtifactStore? store=null"])
    spec.append(f'@c_result("owned_view") @factory({output},0,_dropAgent)')
    spec.append(f'func {method}({", ".join(args)}) as Agent?')
    return " ".join(spec)


def expected_methods():
    close = 'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()'

    def getters(stem, fields):
        for item in fields.split():
            name, kind = item.split("=")
            native = name[0].upper() + name[1:]
            conversion = ' @c_result("cstring")' if kind.startswith("string") else ""
            yield f'extern "xl6Work{stem}{native}" @no_raise @c_const(0){conversion} get {name}() as {kind}'

    names = ("scheduleId", "label", "notify", "ownerSession", "agentProfile", "input")
    schedule_pack = '@c_pack(3,"XL6WorkScheduleText",2,6)' + "".join(
        f' @c_pack_field(3,"{name}",{index},"c_string")' for index, name in enumerate(names, 2))
    schedule_args = ", ".join(("string " + name if i < 2 else "string? " + name + "=null")
                              for i, name in enumerate(names))
    methods = [
        'export class Work',
        'static extern "xworkPathIsProtected" @header("xlang_xwork.h") @no_raise @c_cstr(0) func pathIsProtected(string path) as bool',
        ('static extern "xworkRuntimeConfigInit" @header("xlang_xwork.h") @no_raise @c_output(0) func'
         ' runtimeConfigInit() as RuntimeConfig'),
        ('static extern "xworkErrorCodeName" @header("xlang_xwork.h") @no_raise @c_result("cstring") func'
         ' errorCodeName(c_uint code) as string'),
        *(f'static extern "xworkModel{name}" @header("xlang_xwork.h") @no_raise @c_const(0) func'
          f' model{name}(xllm.ModelError issue) as bool'
          for name in ("HeaderEof", "ToolDraftFault", "IdleStream")),
        'end',
        ('extern "xl6WorkDropError" @header("xlang_xwork_data.h") @no_raise @nonblocking'
         ' @c_result("local_drop") func _dropWorkError(WorkError issue)'),
        ('export extern "xwork_error*" class WorkError @header("xlang_xwork_data.h") @lifetime("owned")'
         ' @policy("xl6WorkErrorPolicy")'),
        'native point handle',
        ('static extern "xworkErrorInit" @no_raise @c_result("owned_view") @factory(0,_dropWorkError)'
         ' @c_inplace("xwork_error") func open() as WorkError'),
        'extern "xl6WorkResetError" @no_raise func reset()',
        'extern "eCode" @c_field get code() as c_uint',
        'extern "xl6WorkErrorMessage" @no_raise @c_const(0) @c_result("cstring") get message() as string',
        'extern "uHttpStatus" @c_field get httpStatus() as c_uint',
        'extern "xl6WorkCopyModelError" @no_raise @c_const(0) func copyModelError(xllm.ModelError output)',
        close,
        'end',
        'export extern "XL6WorkTaskCreation" struct TaskCreation @header("xlang_xwork_data.h")',
        'uint64 taskId',
        'bool created',
        'end',
        ('extern "xl6WorkDropScheduled" @header("xlang_xwork_data.h") @no_raise @nonblocking'
         ' @c_result("local_drop") func _dropScheduled(ScheduledTaskConfig config)'),
        ('export extern "xwork_scheduled_task_config*" class ScheduledTaskConfig'
         ' @header("xlang_xwork_data.h") @lifetime("owned") @policy("xl6WorkScheduledPolicy")'),
        'native point handle',
        ('static extern "xworkScheduledTaskConfigInit" @no_raise @c_result("owned_view")'
         ' @factory(0,_dropScheduled) @c_inplace("xwork_scheduled_task_config") func open() as'
         ' ScheduledTaskConfig'),
        'extern "uSize" @c_field get size() as c_uint',
        'extern "uAbiVersion" @c_field get abiVersion() as c_uint',
        'extern "uOwnerAgentId" @c_field get ownerAgentId() as uint64',
        'extern "uOwnerAgentId" @c_field let ownerAgentId(uint64 value)',
        'extern "uOwnerRunId" @c_field get ownerRunId() as uint64',
        'extern "uOwnerRunId" @c_field let ownerRunId(uint64 value)',
        'extern "uParentTaskId" @c_field get parentTaskId() as uint64',
        'extern "uParentTaskId" @c_field let parentTaskId(uint64 value)',
        'extern "iScheduledAtUs" @c_field get scheduledAtUs() as int64',
        'extern "iScheduledAtUs" @c_field let scheduledAtUs(int64 value)',
        'extern "uScheduleGeneration" @c_field get scheduleGeneration() as uint64',
        'extern "uScheduleGeneration" @c_field let scheduleGeneration(uint64 value)',
        close,
        'end',
        ('extern "xl6WorkDropTaskInfo" @header("xlang_xwork_data.h") @no_raise @nonblocking'
         ' @c_result("local_drop") func _dropTaskInfo(TaskInfo info)'),
        ('export extern "XL6WorkTaskInfo*" class TaskInfo @header("xlang_xwork_data.h") @lifetime("owned")'
         ' @policy("xl6WorkTaskInfoPolicy")'),
        'native point handle',
        ('static extern "xl6WorkInfoInit" @no_raise @c_result("owned_view") @factory(0,_dropTaskInfo)'
         ' @c_inplace("XL6WorkTaskInfo") func open() as TaskInfo'),
        *getters("Info",
                 "size=c_uint abiVersion=c_uint taskId=uint64 ownerAgentId=uint64 ownerRunId=uint64"
                 " parentTaskId=uint64 kind=c_uint state=c_uint revision=uint64 createdAtUs=int64 startedAtUs=int64"
                 " endedAtUs=int64 scheduledAtUs=int64 exitStatusValid=bool exitCode=c_int exitSignal=c_int"
                 " stopReason=c_int noticeTaken=bool ownerSession=string? label=string? notify=string?"
                 " scheduleId=string? scheduleGeneration=uint64"),
        close,
        'end',
        'export extern "XL6WorkTaskWait" struct TaskWait @header("xlang_xwork_data.h")',
        'c_int result',
        'uint64 completedTaskId',
        'end',
        'export extern "xwork_task_event" struct TaskEvent @header("xlang_xwork_data.h")',
        'uint64 uTaskId',
        'uint64 uRevision',
        'c_uint eKind',
        'c_uint eState',
        'int64 iTimestampUs',
        'end',
        ('extern "xl6WorkDropEvents" @header("xlang_xwork_data.h") @no_raise @nonblocking'
         ' @c_result("local_drop") func _dropTaskEvents(TaskEvents output)'),
        ('export extern "XL6WorkTaskEvents*" class TaskEvents @header("xlang_xwork_data.h")'
         ' @lifetime("owned") @policy("xl6WorkTaskEventsPolicy")'),
        'native point handle',
        ('static extern "xl6WorkEventsInit" @no_raise @c_result("owned_view") @factory(0,_dropTaskEvents)'
         ' @c_inplace("XL6WorkTaskEvents") func open() as TaskEvents'),
        'extern "count" @c_field get count() as c_size',
        'extern "nextRevision" @c_field get nextRevision() as uint64',
        'extern "historyLost" @c_field get historyLost() as bool',
        'extern "xl6WorkTaskEventAt" @no_raise @c_const(0) @c_output(2,1) func at(c_size index) as TaskEvent',
        close,
        'end',
        ('extern "xworkTaskOutputUnit" @header("xlang_xwork_data.h") @no_raise @nonblocking'
         ' @c_result("local_drop") func _dropTaskOutput(TaskOutput output)'),
        ('export extern "xwork_task_output*" class TaskOutput @header("xlang_xwork_data.h")'
         ' @lifetime("owned") @policy("xl6WorkTaskOutputPolicy")'),
        'native point handle',
        ('static extern "xworkTaskOutputInit" @no_raise @c_result("owned_view") @factory(0,_dropTaskOutput)'
         ' @c_inplace("xwork_task_output") func open() as TaskOutput'),
        'extern "xl6WorkResetOutput" @no_raise func reset()',
        ('extern "xl6WorkStdout" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"bytes") func'
         ' stdoutBytes() as bytes'),
        'extern "iStdoutSize" @c_field get stdoutSize() as c_size',
        'extern "uStdoutStart" @c_field get stdoutStart() as uint64',
        'extern "uStdoutNext" @c_field get stdoutNext() as uint64',
        'extern "bStdoutDropped" @c_field get stdoutDropped() as bool',
        ('extern "xl6WorkStderr" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"bytes") func'
         ' stderrBytes() as bytes'),
        'extern "iStderrSize" @c_field get stderrSize() as c_size',
        'extern "uStderrStart" @c_field get stderrStart() as uint64',
        'extern "uStderrNext" @c_field get stderrNext() as uint64',
        'extern "bStderrDropped" @c_field get stderrDropped() as bool',
        ('extern "xl6WorkResult" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"bytes") func'
         ' resultBytes() as bytes'),
        'extern "iResultSize" @c_field get resultSize() as c_size',
        'extern "uResultStart" @c_field get resultStart() as uint64',
        'extern "uResultNext" @c_field get resultNext() as uint64',
        'extern "bResultDropped" @c_field get resultDropped() as bool',
        'extern "bComplete" @c_field get complete() as bool',
        close,
        'end',
        'export extern "XL6WorkOccurrence" struct Occurrence @header("xlang_xwork_schedule.h")',
        'int64 nextAtUs',
        'bool hasOccurrence',
        'bool ok',
        'end',
        'export extern "XL6WorkClaimStatus" struct ClaimStatus @header("xlang_xwork_schedule.h")',
        'int64 nextWakeAtUs',
        'bool claimed',
        'bool ok',
        'end',
        ('extern "xl6WorkDropScheduleConfig" @header("xlang_xwork_schedule.h") @no_raise @nonblocking'
         ' @c_result("local_drop") func _dropScheduleConfig(ScheduleConfig value)'),
        ('export extern "xwork_schedule_config*" class ScheduleConfig @header("xlang_xwork_schedule.h")'
         ' @lifetime("owned") @policy("xl6WorkScheduleConfigPolicy")'),
        'native point handle',
        ('static extern "xworkScheduleConfigInit" @no_raise @c_result("owned_view")'
         ' @factory(0,_dropScheduleConfig) @c_inplace("xwork_schedule_config") func open() as ScheduleConfig'),
        'extern "uSize" @c_field get size() as c_uint',
        'extern "uAbiVersion" @c_field get abiVersion() as c_uint',
        'extern "uOwnerAgentId" @c_field get ownerAgentId() as uint64',
        'extern "uOwnerAgentId" @c_field let ownerAgentId(uint64 value)',
        'extern "uOwnerRunId" @c_field get ownerRunId() as uint64',
        'extern "uOwnerRunId" @c_field let ownerRunId(uint64 value)',
        'extern "uParentTaskId" @c_field get parentTaskId() as uint64',
        'extern "uParentTaskId" @c_field let parentTaskId(uint64 value)',
        'extern "eFrequency" @c_field get frequency() as c_uint',
        'extern "eFrequency" @c_field let frequency(c_uint value)',
        'extern "uInterval" @c_field get interval() as c_uint',
        'extern "uInterval" @c_field let interval(c_uint value)',
        'extern "iStartAtUs" @c_field get startAtUs() as int64',
        'extern "iStartAtUs" @c_field let startAtUs(int64 value)',
        'extern "uWeekdayMask" @c_field get weekdayMask() as c_uchar',
        'extern "uWeekdayMask" @c_field let weekdayMask(c_uchar value)',
        'extern "eTimezone" @c_field get timezone() as c_uint',
        'extern "eTimezone" @c_field let timezone(c_uint value)',
        'extern "iUtcOffsetSeconds" @c_field get utcOffsetSeconds() as c_int',
        'extern "iUtcOffsetSeconds" @c_field let utcOffsetSeconds(c_int value)',
        'extern "eFoldPolicy" @c_field get foldPolicy() as c_uint',
        'extern "eFoldPolicy" @c_field let foldPolicy(c_uint value)',
        'extern "eMisfirePolicy" @c_field get misfirePolicy() as c_uint',
        'extern "eMisfirePolicy" @c_field let misfirePolicy(c_uint value)',
        'extern "uMisfireGraceSeconds" @c_field get misfireGraceSeconds() as c_uint',
        'extern "uMisfireGraceSeconds" @c_field let misfireGraceSeconds(c_uint value)',
        'extern "uMaxCatchUp" @c_field get maxCatchUp() as c_uint',
        'extern "uMaxCatchUp" @c_field let maxCatchUp(c_uint value)',
        'extern "eOverlapPolicy" @c_field get overlapPolicy() as c_uint',
        'extern "eOverlapPolicy" @c_field let overlapPolicy(c_uint value)',
        'extern "uMaxConcurrentRuns" @c_field get maxConcurrentRuns() as c_uint',
        'extern "uMaxConcurrentRuns" @c_field let maxConcurrentRuns(c_uint value)',
        'extern "bEnabled" @c_field get enabled() as bool',
        'extern "bEnabled" @c_field let enabled(bool value)',
        ('extern "xl6WorkNextOccurrence" @no_raise ' + schedule_pack +
         ' func nextOccurrence(int64 afterExclusiveUs, WorkError issue, ' + schedule_args + ') as Occurrence'),
        close,
        'end',
        ('extern "xl6WorkDropScheduleInfo" @header("xlang_xwork_schedule.h") @no_raise @nonblocking'
         ' @c_result("local_drop") func _dropScheduleInfo(ScheduleInfo value)'),
        ('export extern "XL6WorkScheduleInfo*" class ScheduleInfo @header("xlang_xwork_schedule.h")'
         ' @lifetime("owned") @policy("xl6WorkScheduleInfoPolicy")'),
        'native point handle',
        ('static extern "xl6WorkScheduleInfoInit" @no_raise @c_result("owned_view")'
         ' @factory(0,_dropScheduleInfo) @c_inplace("XL6WorkScheduleInfo") func open() as ScheduleInfo'),
        *getters("ScheduleInfo",
                 "size=c_uint abiVersion=c_uint generation=uint64 nextOccurrenceAtUs=int64 lastClaimedAtUs=int64"
                 " claimCount=uint64 misfireCount=uint64 activeRuns=c_size configSize=c_uint configAbiVersion=c_uint"
                 " scheduleId=string? label=string? notify=string? ownerSession=string? agentProfile=string?"
                 " input=string? ownerAgentId=uint64 ownerRunId=uint64 parentTaskId=uint64 frequency=c_uint"
                 " interval=c_uint startAtUs=int64 weekdayMask=c_uchar timezone=c_uint utcOffsetSeconds=c_int"
                 " foldPolicy=c_uint misfirePolicy=c_uint misfireGraceSeconds=c_uint maxCatchUp=c_uint"
                 " overlapPolicy=c_uint maxConcurrentRuns=c_uint enabled=bool"),
        close,
        'end',
        ('extern "xl6WorkDropScheduleClaim" @header("xlang_xwork_schedule.h") @no_raise @nonblocking'
         ' @c_result("local_drop") func _dropScheduleClaim(ScheduleClaim value)'),
        ('export extern "XL6WorkScheduleClaim*" class ScheduleClaim @header("xlang_xwork_schedule.h")'
         ' @lifetime("owned") @policy("xl6WorkScheduleClaimPolicy")'),
        'native point handle',
        ('static extern "xl6WorkScheduleClaimInit" @no_raise @c_result("owned_view")'
         ' @factory(0,_dropScheduleClaim) @c_inplace("XL6WorkScheduleClaim") func open() as ScheduleClaim'),
        *getters("ScheduleClaim",
                 "size=c_uint abiVersion=c_uint taskId=uint64 scheduleGeneration=uint64 occurrenceAtUs=int64"
                 " scheduleId=string? label=string? agentProfile=string? input=string?"),
        close,
        'end',
        'extern "xl6WorkDropMcpStdioConfig" @header("xlang_xwork_mcp_client.h") @no_raise @nonblocking @c_result("local_drop") func _dropMcpStdioConfig(McpStdioConfig value)',
        'export extern "xwork_mcp_stdio_config*" class McpStdioConfig @header("xlang_xwork_mcp_client.h") @lifetime("owned") @policy("xl6WorkMcpStdioConfigPolicy")',
        'native point handle',
        'static extern "xworkMcpStdioConfigInit" @no_raise @c_result("owned_view") @factory(0,_dropMcpStdioConfig) @c_inplace("xwork_mcp_stdio_config") func open() as McpStdioConfig',
        'extern "uStartupTimeoutMs" @c_field get startupTimeoutMs() as c_uint',
        'extern "uStartupTimeoutMs" @c_field let startupTimeoutMs(c_uint value)',
        'extern "uRequestTimeoutMs" @c_field get requestTimeoutMs() as c_uint',
        'extern "uRequestTimeoutMs" @c_field let requestTimeoutMs(c_uint value)',
        'extern "iMaxMessageBytes" @c_field get maxMessageBytes() as c_size',
        'extern "iMaxMessageBytes" @c_field let maxMessageBytes(c_size value)',
        'extern "iMaxTools" @c_field get maxTools() as c_size',
        'extern "iMaxTools" @c_field let maxTools(c_size value)',
        'extern "uDefaultToolEffects" @c_field get defaultToolEffects() as uint64',
        'extern "uDefaultToolEffects" @c_field let defaultToolEffects(uint64 value)',
        'extern "bTrustReadOnlyAnnotations" @c_field get trustReadOnlyAnnotations() as bool',
        'extern "bTrustReadOnlyAnnotations" @c_field let trustReadOnlyAnnotations(bool value)',
        'extern "uDeadline" @c_field get deadline() as uint64',
        'extern "uDeadline" @c_field let deadline(uint64 value)',
        'extern "iArgumentCount" @c_field get argumentCount() as c_size',
        'extern "sProtocolVersion" @c_field @c_result("cstring") get protocolVersion() as string',
        'extern "xl6WorkMcpStdioArguments" @no_raise @c_array_group(1,0,1,"size_t",1) @c_array_input(1,0,"const char* const*","c_string") func setArguments(array<string> values, int count=-1) as bool',
        close,
        'end',
        'extern "xl6WorkDropMcpInfo" @header("xlang_xwork_mcp_client.h") @no_raise @nonblocking @c_result("local_drop") func _dropMcpInfo(McpInfo value)',
        'export extern "xwork_mcp_info*" class McpInfo @header("xlang_xwork_mcp_client.h") @lifetime("owned") @policy("xl6WorkMcpInfoPolicy")',
        'native point handle',
        'static extern "xl6WorkMcpInfoInit" @no_raise @c_result("owned_view") @factory(0,_dropMcpInfo) @c_inplace("xwork_mcp_info") func open() as McpInfo',
        'extern "sServerName" @c_field @c_result("cstring") get serverName() as string?',
        'extern "sProtocolVersion" @c_field @c_result("cstring") get protocolVersion() as string?',
        'extern "sToolSource" @c_field @c_result("cstring") get toolSource() as string?',
        'extern "iToolCount" @c_field get toolCount() as c_size',
        'extern "uRequestsCompleted" @c_field get requestsCompleted() as uint64',
        'extern "bConnected" @c_field get connected() as bool',
        'extern "bServerSupportsToolListChanges" @c_field get serverSupportsToolListChanges() as bool',
        close,
        'end',
        'extern "xl6WorkDropMcpClient" @header("xlang_xwork_mcp_client.h") @no_raise func _dropMcpClient(McpClient value)',
        'export extern "XL6WorkMcpClient*" class McpClient @header("xlang_xwork_mcp_client.h") @lifetime("owned") @policy("xl6WorkMcpClientPolicy")',
        'native point handle',
        'static extern "xl6WorkOpenMcpClient" @no_raise @c_const(0) @c_pack(2,"XL6WorkMcpProgram",2,4) @c_pack_field(2,"server",2,"c_string") @c_pack_field(2,"program",3,"c_string") @c_pack_field(2,"directory",4,"c_string") @c_pack_field(2,"protocol",5,"c_string") @c_result("owned_view") @factory(3,0,_dropMcpClient) func open(McpStdioConfig config, WorkError issue, string server, string program, string? directory=null, string? revision=null) as McpClient?',
        'extern "xl6WorkMcpConnect" @no_raise func connect(WorkError issue) as bool',
        'extern "xl6WorkMcpRefreshTools" @no_raise func refreshTools(Agent agent, WorkError issue) as bool',
        'extern "xl6WorkMcpCall" @no_raise @c_cstr(0) @c_cstr(1) func callTool(string name, string argumentsJson, uint64 deadline, ToolOutput result, WorkError issue) as c_int',
        'extern "xl6WorkMcpGetInfo" @no_raise @c_const(0) func getInfo(McpInfo info) as bool',
        close,
        'end',
        'export extern "XL6WorkMcpReplaceResult" struct McpReplaceResult @header("xlang_xwork_mcp.h")',
        'bool ok',
        'c_size replaced',
        'end',
        'export extern "XL6WorkAuthorizationRequest*" class McpAuthorizationRequest @header("xlang_xwork_mcp.h") @lifetime("callback")',
        'native point handle',
        'extern "server" @c_field @c_result("cstring") get serverId() as string',
        'extern "endpoint" @c_field @c_result("cstring") get endpoint() as string',
        'extern "refresh" @c_field get refresh() as bool',
        'extern "deadline" @c_field get deadline() as uint64',
        'extern "capacity" @c_field get capacity() as c_size',
        'extern "xl6WorkAuthorizationCancelled" @no_raise @c_const(0) get cancelled() as bool',
        'extern "xl6WorkWriteAuthorization" @no_raise @c_text_view(0) func setHeader(string value) as bool',
        'end',
        'export typedef AuthorizeMcp = func(McpAuthorizationRequest) as bool',
        'extern "xl6WorkDropAuthorization" @header("xlang_xwork_mcp.h") @no_raise func _dropAuthorization(McpAuthorization value)',
        'export extern "XL6WorkAuthorization*" class McpAuthorization @header("xlang_xwork_mcp.h") @lifetime("owned") @policy("xl6WorkMcpAuthorizationPolicy")',
        'native point handle',
        close,
        'end',
        'extern "xl6WorkDropMcpServerConfig" @header("xlang_xwork_mcp.h") @no_raise @nonblocking @c_result("local_drop") func _dropMcpServerConfig(McpServerConfig value)',
        'export extern "xwork_mcp_server_config*" class McpServerConfig @header("xlang_xwork_mcp.h") @lifetime("owned") @policy("xl6WorkMcpServerConfigPolicy")',
        'native point handle',
        'static extern "xworkMcpServerConfigInit" @no_raise @c_result("owned_view") @factory(0,_dropMcpServerConfig) @c_inplace("xwork_mcp_server_config") func open() as McpServerConfig',
        'extern "bInheritEnvironment" @c_field get inheritEnvironment() as bool',
        'extern "bInheritEnvironment" @c_field let inheritEnvironment(bool value)',
        'extern "uStartupTimeoutMs" @c_field get startupTimeoutMs() as c_uint',
        'extern "uStartupTimeoutMs" @c_field let startupTimeoutMs(c_uint value)',
        'extern "uRequestTimeoutMs" @c_field get requestTimeoutMs() as c_uint',
        'extern "uRequestTimeoutMs" @c_field let requestTimeoutMs(c_uint value)',
        'extern "iMaxMessageBytes" @c_field get maxMessageBytes() as c_size',
        'extern "iMaxMessageBytes" @c_field let maxMessageBytes(c_size value)',
        'extern "iMaxTools" @c_field get maxTools() as c_size',
        'extern "iMaxTools" @c_field let maxTools(c_size value)',
        'extern "bTrustReadOnlyAnnotations" @c_field get trustReadOnlyAnnotations() as bool',
        'extern "bTrustReadOnlyAnnotations" @c_field let trustReadOnlyAnnotations(bool value)',
        'extern "bEnabled" @c_field get enabled() as bool',
        'extern "bEnabled" @c_field let enabled(bool value)',
        'extern "bAutoReconnect" @c_field get autoReconnect() as bool',
        'extern "bAutoReconnect" @c_field let autoReconnect(bool value)',
        'extern "eTransport" @c_field get transport() as c_uint',
        'extern "eTransport" @c_field let transport(c_uint value)',
        'extern "uDeadline" @c_field get deadline() as uint64',
        'extern "uDeadline" @c_field let deadline(uint64 value)',
        'extern "uDefaultToolEffects" @c_field get defaultToolEffects() as uint64',
        'extern "uDefaultToolEffects" @c_field let defaultToolEffects(uint64 value)',
        'extern "iArgumentCount" @c_field get argumentCount() as c_size',
        'extern "iAllowedToolCount" @c_field get allowedToolCount() as c_size',
        'extern "iDeniedToolCount" @c_field get deniedToolCount() as c_size',
        'extern "iEnvironmentCount" @c_field get environmentCount() as c_size',
        'extern "iHttpHeaderCount" @c_field get httpHeaderCount() as c_size',
        'extern "sServerId" @c_field @c_result("cstring") get serverId() as string?',
        'extern "sProtocolVersion" @c_field @c_result("cstring") get protocolVersion() as string',
        'extern "xl6WorkMcpReset" @no_raise func reset()',
        'extern "xl6WorkMcpConfigure" @no_raise @c_pack(1,"XL6WorkMcpIdentity",0,6) @c_pack_field(1,"id",0,"c_string") @c_pack_field(1,"summary",1,"c_string") @c_pack_field(1,"program",2,"c_string") @c_pack_field(1,"directory",3,"c_string") @c_pack_field(1,"endpoint",4,"c_string") @c_pack_field(1,"protocol",5,"c_string") func configure(string id, string summary, string? program=null, string? directory=null, string? endpoint=null, string? revision=null) as bool',
        'extern "xl6WorkMcpAddEnvironment" @no_raise @c_cstr(0) @c_cstr(1) func addEnvironment(string name, string value) as bool',
        'extern "xl6WorkMcpAddEnvironment" @no_raise @c_cstr(0) @c_null(2,"const char*") func removeEnvironment(string name) as bool',
        'extern "xl6WorkMcpAddHeader" @no_raise @c_cstr(0) @c_cstr(1) func addHeader(string name, string value) as bool',
        'extern "xl6WorkMcpArguments" @no_raise @c_array_group(1,0,1,"size_t",1) @c_array_input(1,0,"const char* const*","c_string") func setArguments(array<string> values, int count=-1) as bool',
        'extern "xl6WorkMcpAllowed" @no_raise @c_array_group(1,0,1,"size_t",1) @c_array_input(1,0,"const char* const*","c_string") func setAllowedTools(array<string> values, int count=-1) as bool',
        'extern "xl6WorkMcpDenied" @no_raise @c_array_group(1,0,1,"size_t",1) @c_array_input(1,0,"const char* const*","c_string") func setDeniedTools(array<string> values, int count=-1) as bool',
        close,
        'end',
        'extern "xl6WorkDropMcpServers" @header("xlang_xwork_mcp.h") @no_raise @nonblocking @c_result("local_drop") func _dropMcpServers(McpServers value)',
        'export extern "XL6WorkMcpServers*" class McpServers @header("xlang_xwork_mcp.h") @lifetime("owned") @policy("xl6WorkMcpServersPolicy")',
        'native point handle',
        'static extern "xl6WorkMcpServersInit" @no_raise @c_result("owned_view") @factory(0,_dropMcpServers) @c_inplace("XL6WorkMcpServers") func open() as McpServers',
        'extern "count" @c_field get count() as c_size',
        'extern "xl6WorkMcpTake" @no_raise func take(McpServerConfig config) as bool',
        close,
        'end',
        'extern "xl6WorkDropSkillOutput" @header("xlang_xwork_skills.h") @no_raise @nonblocking @c_result("local_drop") func _dropSkillOutput(SkillOutput value)',
        'export extern "XL6WorkSkillOutput*" class SkillOutput @header("xlang_xwork_skills.h") @lifetime("owned") @policy("xl6WorkSkillOutputPolicy")',
        'native point handle',
        'static extern "xl6WorkInitSkillOutput" @no_raise @c_result("owned_view") @factory(0,_dropSkillOutput) @c_inplace("XL6WorkSkillOutput") func open() as SkillOutput',
        'extern "size" @c_field get size() as c_size',
        'extern "xl6WorkSkillText" @no_raise @c_const(0) @c_result("cstring") get text() as string?',
        'extern "xl6WorkSkillBytes" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"bytes") func dataBytes() as bytes',
        close,
        'end',
        'extern "xworkSkillDestroy" @header("xlang_xwork_skills.h") @no_raise func _dropSkill(Skill value)',
        'export extern "xwork_skill_document*" class Skill @header("xlang_xwork_skills.h") @lifetime("owned") @policy("xl6WorkSkillPolicy")',
        'native point handle',
        'static extern "xl6WorkSkillParse" @no_raise @c_text_view(0) @c_result("owned_view") @factory(2,0,_dropSkill) func parse(string text, WorkError issue) as Skill?',
        'static extern "xl6WorkSkillHeaderBytes" @no_raise @c_text_view(0) func headerBytes(string text, bool endOfFile=false) as c_size',
        'static extern "xworkSkillResourcePathValid" @no_raise @c_cstr(0) func resourcePathValid(string path) as bool',
        'static extern "xl6WorkSkillExpand" @no_raise @c_array_group(0,0,1,"size_t",1) @c_array_input(0,0,"const char* const*","c_string") @c_cstr(2) @c_cstr(3) @c_cstr(4) func expand(array<string> names, int count, string text, string directory, string arguments, SkillOutput output, WorkError issue) as bool',
        'extern "xl6WorkSkillExpandTemplate" @no_raise @c_const(0) @c_cstr(0) @c_cstr(1) @c_cstr(2) func expandTemplate(string text, string directory, string arguments, SkillOutput output, WorkError issue) as bool',
        'extern "xl6WorkSkillName" @no_raise @c_const(0) @c_result("cstring") get name() as string',
        'extern "xl6WorkSkillDescription" @no_raise @c_const(0) @c_result("cstring") get description() as string',
        'extern "xl6WorkSkillDigest" @no_raise @c_const(0) @c_result("cstring") get digest() as string',
        'extern "xl6WorkSkillVersion" @no_raise @c_const(0) @c_result("cstring") get version() as string?',
        'extern "xl6WorkSkillLicense" @no_raise @c_const(0) @c_result("cstring") get license() as string?',
        'extern "xl6WorkSkillCompatibility" @no_raise @c_const(0) @c_result("cstring") get compatibility() as string?',
        'extern "xl6WorkSkillArgumentHint" @no_raise @c_const(0) @c_result("cstring") get argumentHint() as string?',
        'extern "xl6WorkSkillAutoInvoke" @no_raise @c_const(0) get autoInvoke() as bool',
        'extern "xl6WorkSkillUserInvocable" @no_raise @c_const(0) get userInvocable() as bool',
        'extern "xl6WorkSkillAutoResources" @no_raise @c_const(0) get autoResources() as bool',
        'extern "xl6WorkSkillBodyBytes" @no_raise @c_const(0) get bodyBytes() as c_size',
        'extern "xl6WorkSkillToolCount" @no_raise @c_const(0) get toolCount() as c_size',
        'extern "xl6WorkSkillToolAt" @no_raise @c_const(0) @c_result("cstring") func toolAt(c_size index) as string?',
        'extern "xl6WorkSkillMcpCount" @no_raise @c_const(0) get mcpCount() as c_size',
        'extern "xl6WorkSkillMcpAt" @no_raise @c_const(0) @c_result("cstring") func mcpAt(c_size index) as string?',
        'extern "xl6WorkSkillPermissionCount" @no_raise @c_const(0) get permissionCount() as c_size',
        'extern "xl6WorkSkillPermissionAt" @no_raise @c_const(0) @c_result("cstring") func permissionAt(c_size index) as string?',
        'extern "xl6WorkSkillArgumentCount" @no_raise @c_const(0) get argumentCount() as c_size',
        'extern "xl6WorkSkillArgumentAt" @no_raise @c_const(0) @c_result("cstring") func argumentAt(c_size index) as string?',
        'extern "xl6WorkSkillScriptCount" @no_raise @c_const(0) get scriptCount() as c_size',
        'extern "xl6WorkSkillScriptAt" @no_raise @c_const(0) @c_result("cstring") func scriptAt(c_size index) as string?',
        'extern "xl6WorkSkillTemplateCount" @no_raise @c_const(0) get templateCount() as c_size',
        'extern "xl6WorkSkillTemplateAt" @no_raise @c_const(0) @c_result("cstring") func templateAt(c_size index) as string?',
        'extern "xl6WorkSkillAssetCount" @no_raise @c_const(0) get assetCount() as c_size',
        'extern "xl6WorkSkillAssetAt" @no_raise @c_const(0) @c_result("cstring") func assetAt(c_size index) as string?',
        close,
        'end',
        'export extern "XL6WorkSkillRequest*" class SkillRequest @header("xlang_xwork_skill_catalog.h") @lifetime("callback")',
        'native point handle',
        'extern "requirement" @c_field get requirement() as c_uint',
        'extern "name" @c_field @c_result("cstring") get requested() as string',
        'extern "limit" @c_field get limit() as c_size',
        'extern "xl6WorkSkillSupply" @no_raise @c_span(0,"const uint8_t*","size_t") func provide(bytes data) as bool',
        'extern "xl6WorkSkillRequestId" @no_raise @c_const(0) @c_result("cstring") get id() as string',
        'extern "xl6WorkSkillRequestOrigin" @no_raise @c_const(0) @c_result("cstring") get origin() as string',
        'extern "xl6WorkSkillRequestDirectory" @no_raise @c_const(0) @c_result("cstring") get directory() as string',
        'extern "xl6WorkSkillRequestName" @no_raise @c_const(0) @c_result("cstring") get name() as string',
        'extern "xl6WorkSkillRequestDescription" @no_raise @c_const(0) @c_result("cstring") get description() as string',
        'extern "xl6WorkSkillRequestDigest" @no_raise @c_const(0) @c_result("cstring") get digest() as string',
        'extern "xl6WorkSkillRequestVersion" @no_raise @c_const(0) @c_result("cstring") get version() as string?',
        'extern "xl6WorkSkillRequestLicense" @no_raise @c_const(0) @c_result("cstring") get license() as string?',
        'extern "xl6WorkSkillRequestCompatibility" @no_raise @c_const(0) @c_result("cstring") get compatibility() as string?',
        'extern "xl6WorkSkillRequestArgumentHint" @no_raise @c_const(0) @c_result("cstring") get argumentHint() as string?',
        'extern "xl6WorkSkillRequestAutoInvoke" @no_raise @c_const(0) get autoInvoke() as bool',
        'extern "xl6WorkSkillRequestUserInvocable" @no_raise @c_const(0) get userInvocable() as bool',
        'extern "xl6WorkSkillRequestAutoResources" @no_raise @c_const(0) get autoResources() as bool',
        'extern "xl6WorkSkillRequestBodyBytes" @no_raise @c_const(0) get bodyBytes() as c_size',
        'extern "xl6WorkSkillRequestToolCount" @no_raise @c_const(0) get toolCount() as c_size',
        'extern "xl6WorkSkillRequestToolAt" @no_raise @c_const(0) @c_result("cstring") func toolAt(c_size index) as string?',
        'extern "xl6WorkSkillRequestMcpCount" @no_raise @c_const(0) get mcpCount() as c_size',
        'extern "xl6WorkSkillRequestMcpAt" @no_raise @c_const(0) @c_result("cstring") func mcpAt(c_size index) as string?',
        'extern "xl6WorkSkillRequestPermissionCount" @no_raise @c_const(0) get permissionCount() as c_size',
        'extern "xl6WorkSkillRequestPermissionAt" @no_raise @c_const(0) @c_result("cstring") func permissionAt(c_size index) as string?',
        'extern "xl6WorkSkillRequestArgumentCount" @no_raise @c_const(0) get argumentCount() as c_size',
        'extern "xl6WorkSkillRequestArgumentAt" @no_raise @c_const(0) @c_result("cstring") func argumentAt(c_size index) as string?',
        'extern "xl6WorkSkillRequestScriptCount" @no_raise @c_const(0) get scriptCount() as c_size',
        'extern "xl6WorkSkillRequestScriptAt" @no_raise @c_const(0) @c_result("cstring") func scriptAt(c_size index) as string?',
        'extern "xl6WorkSkillRequestTemplateCount" @no_raise @c_const(0) get templateCount() as c_size',
        'extern "xl6WorkSkillRequestTemplateAt" @no_raise @c_const(0) @c_result("cstring") func templateAt(c_size index) as string?',
        'extern "xl6WorkSkillRequestAssetCount" @no_raise @c_const(0) get assetCount() as c_size',
        'extern "xl6WorkSkillRequestAssetAt" @no_raise @c_const(0) @c_result("cstring") func assetAt(c_size index) as string?',
        'end',
        'export typedef CheckSkill = func(SkillRequest) as bool',
        'export typedef ReadSkill = func(SkillRequest) as bool',
        'extern "xl6WorkDropSkillAccess" @header("xlang_xwork_skill_catalog.h") @no_raise func _dropSkillAccess(SkillAccess value)',
        'export extern "XL6WorkSkillAccess*" class SkillAccess @header("xlang_xwork_skill_catalog.h") @lifetime("owned") @policy("xl6WorkSkillAccessPolicy")',
        'native point handle',
        'static extern "xl6WorkOpenSkillAccess" @no_raise @c_pack(0,"XL6WorkSkillCallbacks",0,2) @c_pack_callback_group(0,"user",1,"optional") @c_pack_field(0,"allow",0,"owned_callback") @c_pack_field(0,"read",1,"owned_callback") @c_owned_callback(0,-1,"XL6SessionCallbackOwner",0) @c_owned_callback(1,-1,"XL6SessionCallbackOwner",0) @c_result("owned_view") @factory(2,0,_dropSkillAccess) func open(CheckSkill allow, ReadSkill? reader=null) as SkillAccess',
        close,
        'end',
        'extern "xl6WorkDropSkillPage" @header("xlang_xwork_skill_catalog.h") @no_raise func _dropSkillPage(SkillPage value)',
        'export extern "XL6WorkSkillPage*" class SkillPage @header("xlang_xwork_skill_catalog.h") @lifetime("owned") @policy("xl6WorkSkillPagePolicy")',
        'native point handle',
        'extern "count" @c_field get count() as c_size',
        'extern "cursor" @c_field get cursor() as c_size',
        'extern "index" @c_field get index() as c_size',
        'extern "capacity" @c_field get capacity() as c_size',
        'extern "xl6WorkSkillSelect" @no_raise func select(c_size index) as bool',
        'extern "xl6WorkSkillPageId" @no_raise @c_const(0) @c_result("cstring") get id() as string?',
        'extern "xl6WorkSkillPageOrigin" @no_raise @c_const(0) @c_result("cstring") get origin() as string?',
        'extern "xl6WorkSkillPageDirectory" @no_raise @c_const(0) @c_result("cstring") get directory() as string?',
        'extern "xl6WorkSkillPageName" @no_raise @c_const(0) @c_result("cstring") get name() as string?',
        'extern "xl6WorkSkillPageDescription" @no_raise @c_const(0) @c_result("cstring") get description() as string?',
        'extern "xl6WorkSkillPageDigest" @no_raise @c_const(0) @c_result("cstring") get digest() as string?',
        'extern "xl6WorkSkillPageVersion" @no_raise @c_const(0) @c_result("cstring") get version() as string?',
        'extern "xl6WorkSkillPageLicense" @no_raise @c_const(0) @c_result("cstring") get license() as string?',
        'extern "xl6WorkSkillPageCompatibility" @no_raise @c_const(0) @c_result("cstring") get compatibility() as string?',
        'extern "xl6WorkSkillPageArgumentHint" @no_raise @c_const(0) @c_result("cstring") get argumentHint() as string?',
        'extern "xl6WorkSkillPageAutoInvoke" @no_raise @c_const(0) get autoInvoke() as bool',
        'extern "xl6WorkSkillPageUserInvocable" @no_raise @c_const(0) get userInvocable() as bool',
        'extern "xl6WorkSkillPageAutoResources" @no_raise @c_const(0) get autoResources() as bool',
        'extern "xl6WorkSkillPageBodyBytes" @no_raise @c_const(0) get bodyBytes() as c_size',
        'extern "xl6WorkSkillPageToolCount" @no_raise @c_const(0) get toolCount() as c_size',
        'extern "xl6WorkSkillPageToolAt" @no_raise @c_const(0) @c_result("cstring") func toolAt(c_size index) as string?',
        'extern "xl6WorkSkillPageMcpCount" @no_raise @c_const(0) get mcpCount() as c_size',
        'extern "xl6WorkSkillPageMcpAt" @no_raise @c_const(0) @c_result("cstring") func mcpAt(c_size index) as string?',
        'extern "xl6WorkSkillPagePermissionCount" @no_raise @c_const(0) get permissionCount() as c_size',
        'extern "xl6WorkSkillPagePermissionAt" @no_raise @c_const(0) @c_result("cstring") func permissionAt(c_size index) as string?',
        'extern "xl6WorkSkillPageArgumentCount" @no_raise @c_const(0) get argumentCount() as c_size',
        'extern "xl6WorkSkillPageArgumentAt" @no_raise @c_const(0) @c_result("cstring") func argumentAt(c_size index) as string?',
        'extern "xl6WorkSkillPageScriptCount" @no_raise @c_const(0) get scriptCount() as c_size',
        'extern "xl6WorkSkillPageScriptAt" @no_raise @c_const(0) @c_result("cstring") func scriptAt(c_size index) as string?',
        'extern "xl6WorkSkillPageTemplateCount" @no_raise @c_const(0) get templateCount() as c_size',
        'extern "xl6WorkSkillPageTemplateAt" @no_raise @c_const(0) @c_result("cstring") func templateAt(c_size index) as string?',
        'extern "xl6WorkSkillPageAssetCount" @no_raise @c_const(0) get assetCount() as c_size',
        'extern "xl6WorkSkillPageAssetAt" @no_raise @c_const(0) @c_result("cstring") func assetAt(c_size index) as string?',
        close,
        'end',
        'extern "xl6WorkDropSkillCatalog" @header("xlang_xwork_skill_catalog.h") @no_raise func _dropSkillCatalog(SkillCatalog value)',
        'export extern "XL6WorkSkillCatalog*" class SkillCatalog @header("xlang_xwork_skill_catalog.h") @lifetime("owned") @policy("xl6WorkSkillCatalogPolicy")',
        'native point handle',
        'static extern "xl6WorkOpenSkillCatalog" @no_raise @c_array_group(0,0,5,"size_t",5) @c_array_record(0,"xwork_skill_source") @c_array_field(0,"Id",0,"c_string") @c_array_field(0,"Origin",1,"c_string") @c_array_field(0,"Directory",2,"c_string") @c_array_span_field(0,"Text","Bytes",3,"const char*","size_t") @c_array_field(0,"Priority",4,"value") @c_result("owned_view") @factory(3,0,_dropSkillCatalog) func open(array<string> ids, array<string> origins, array<string> directories, array<string> documents, array<c_int> priorities, int count, WorkError issue) as SkillCatalog?',
        'extern "xl6WorkSkillSearch" @no_raise @c_cstr(1) @c_result("owned_view") @factory(6,0,_dropSkillPage) func search(SkillAccess access, string query="", c_size cursor=0, c_size capacity=16, bool userSelected=false) as SkillPage',
        'extern "xl6WorkSkillSearchInto" @no_raise @c_cstr(2) func searchInto(SkillAccess access, SkillPage page, string query="", c_size cursor=0, bool userSelected=false) as bool',
        'extern "xl6WorkSkillInvoke" @no_raise @c_cstr(1) @c_cstr(2) @c_cstr(3) func invoke(SkillAccess access, string id, string digest, string arguments, SkillOutput output, WorkError issue, bool userSelected=false) as bool',
        'extern "xl6WorkSkillRead" @no_raise @c_cstr(1) @c_cstr(2) @c_cstr(3) func read(SkillAccess access, string id, string digest, string path, c_size limit, SkillOutput output, WorkError issue, bool userSelected=false) as bool',
        close,
        'end',
        'extern "xl6WorkDropMcpSelection" @header("xlang_xwork_catalog.h") @no_raise @nonblocking @c_result("local_drop") func _dropMcpSelection(McpSelection value)',
        'export extern "xwork_mcp_selection*" class McpSelection @header("xlang_xwork_catalog.h") @lifetime("owned") @policy("xl6WorkMcpSelectionPolicy")',
        'native point handle',
        'static extern "xl6WorkInitMcpSelection" @no_raise @c_result("owned_view") @factory(0,_dropMcpSelection) @c_inplace("xwork_mcp_selection") func open() as McpSelection',
        'extern "xl6WorkSetMcpSelection" @no_raise @c_cstr(0) @c_cstr(1) @c_cstr(2) @c_cstr(3) func set(string server, string remote, string wire, string definition) as bool',
        'extern "xl6WorkSelectionServer" @no_raise @c_const(0) @c_result("cstring") get server() as string',
        'extern "xl6WorkSelectionRemote" @no_raise @c_const(0) @c_result("cstring") get remote() as string',
        'extern "xl6WorkSelectionWire" @no_raise @c_const(0) @c_result("cstring") get wire() as string',
        'extern "xl6WorkSelectionDefinition" @no_raise @c_const(0) @c_result("cstring") get definition() as string',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        'end',
        'extern "xl6WorkDropMcpServerInfo" @header("xlang_xwork_mcp.h") @no_raise @nonblocking @c_result("local_drop") func _dropMcpServerInfo(McpServerInfo value)',
        'export extern "XL6WorkMcpServerInfo*" class McpServerInfo @header("xlang_xwork_mcp.h") @lifetime("owned") @policy("xl6WorkMcpServerInfoPolicy")',
        'native point handle',
        'static extern "xl6WorkMcpServerInfoInit" @no_raise @c_result("owned_view") @factory(0,_dropMcpServerInfo) @c_inplace("XL6WorkMcpServerInfo") func open() as McpServerInfo',
        'extern "xl6WorkMcpServerId" @no_raise @c_const(0) @c_result("cstring") get serverId() as string?',
        'extern "xl6WorkMcpSummary" @no_raise @c_const(0) @c_result("cstring") get summary() as string?',
        'extern "xl6WorkMcpProtocol" @no_raise @c_const(0) @c_result("cstring") get protocolVersion() as string?',
        'extern "xl6WorkMcpSource" @no_raise @c_const(0) @c_result("cstring") get toolSource() as string?',
        'extern "xl6WorkMcpState" @no_raise @c_const(0) get state() as c_uint',
        'extern "xl6WorkMcpGeneration" @no_raise @c_const(0) get schemaGeneration() as uint64',
        'extern "xl6WorkMcpExpires" @no_raise @c_const(0) get schemaExpiresUs() as uint64',
        'extern "xl6WorkMcpToolCount" @no_raise @c_const(0) get discoveredToolCount() as c_size',
        'extern "xl6WorkMcpRequests" @no_raise @c_const(0) get requestsCompleted() as uint64',
        'extern "xl6WorkMcpEnabled" @no_raise @c_const(0) get enabled() as bool',
        'extern "xl6WorkMcpConnected" @no_raise @c_const(0) get connected() as bool',
        'extern "xl6WorkMcpDiscovered" @no_raise @c_const(0) get toolsDiscovered() as bool',
        'extern "xl6WorkMcpListChanges" @no_raise @c_const(0) get serverSupportsToolListChanges() as bool',
        'extern "xl6WorkMcpTransport" @no_raise @c_const(0) get transport() as c_uint',
        'extern "xl6WorkMcpEndpoint" @no_raise @c_const(0) @c_result("cstring") get endpoint() as string?',
        close,
        'end',
        'extern "xl6WorkDropMcpJson" @header("xlang_xwork_mcp.h") @no_raise @nonblocking @c_result("local_drop") func _dropMcpJson(McpJson value)',
        'export extern "XL6WorkMcpJson*" class McpJson @header("xlang_xwork_mcp.h") @lifetime("owned") @policy("xl6WorkMcpJsonPolicy")',
        'native point handle',
        'static extern "xl6WorkMcpJsonInit" @no_raise @c_result("owned_view") @factory(0,_dropMcpJson) @c_inplace("XL6WorkMcpJson") func open() as McpJson',
        'extern "text" @c_field @c_result("cstring") get text() as string?',
        close,
        'end',
        'extern "xl6WorkDropArtifactInfo" @header("xlang_xwork_artifacts.h") @no_raise @nonblocking @c_result("local_drop") func _dropArtifactInfo(ArtifactInfo value)',
        'export extern "XL6WorkArtifactInfo*" class ArtifactInfo @header("xlang_xwork_artifacts.h") @lifetime("owned") @policy("xl6WorkArtifactInfoPolicy")',
        'native point handle',
        'static extern "xl6WorkArtifactInfoInit" @no_raise @c_result("owned_view") @factory(0,_dropArtifactInfo) @c_inplace("XL6WorkArtifactInfo") func open() as ArtifactInfo',
        'extern "xl6WorkArtifactId" @no_raise @c_const(0) get artifactId() as uint64',
        'extern "xl6WorkArtifactKind" @no_raise @c_const(0) get kind() as c_uint',
        'extern "xl6WorkArtifactCreatedAtUs" @no_raise @c_const(0) get createdAtUs() as int64',
        'extern "xl6WorkArtifactAgentId" @no_raise @c_const(0) get agentId() as uint64',
        'extern "xl6WorkArtifactRunId" @no_raise @c_const(0) get runId() as uint64',
        'extern "xl6WorkArtifactTaskId" @no_raise @c_const(0) get taskId() as uint64',
        'extern "xl6WorkArtifactSource" @no_raise @c_const(0) @c_result("cstring") get source() as string?',
        'extern "xl6WorkArtifactPath" @no_raise @c_const(0) @c_result("cstring") get path() as string?',
        'extern "xl6WorkArtifactMediaType" @no_raise @c_const(0) @c_result("cstring") get mediaType() as string?',
        'extern "xl6WorkArtifactSizeBytes" @no_raise @c_const(0) get sizeBytes() as uint64',
        'extern "xl6WorkArtifactSha256" @no_raise @c_const(0) @c_result("cstring") get sha256() as string',
        close,
        'end',
        'extern "xworkArtifactChunkUnit" @header("xlang_xwork_artifacts.h") @no_raise @nonblocking @c_result("local_drop") func _dropArtifactChunk(ArtifactChunk value)',
        'export extern "xwork_artifact_chunk*" class ArtifactChunk @header("xlang_xwork_artifacts.h") @lifetime("owned") @policy("xl6WorkArtifactChunkPolicy")',
        'native point handle',
        'static extern "xworkArtifactChunkInit" @no_raise @c_result("owned_view") @factory(0,_dropArtifactChunk) @c_inplace("xwork_artifact_chunk") func open() as ArtifactChunk',
        'extern "iSize" @c_field get size() as c_size',
        'extern "uOffset" @c_field get offset() as uint64',
        'extern "uTotalSize" @c_field get totalSize() as uint64',
        'extern "bEof" @c_field get eof() as bool',
        'extern "xl6WorkChunkBytes" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"bytes") func dataBytes() as bytes',
        close,
        'end',
        ('extern "xworkRuntimeRelease" @header("xlang_xwork_data.h") @no_raise func _dropRuntime(Runtime'
         ' value)'),
        ('export extern "xwork_runtime*" class Runtime @header("xlang_xwork_data.h") @lifetime("owned")'
         ' @policy("xl6WorkRuntimePolicy")'),
        'native point handle',
        ('static extern "xl6WorkOpenDefault" @no_raise @c_null(0,"const xwork_runtime_config*")'
         ' @c_result("owned_view") @factory(2,0,_dropRuntime) func open(WorkError issue) as Runtime?'),
        ('static extern "xl6WorkOpen" @no_raise @c_ref(0) @c_result("owned_view") @factory(2,0,_dropRuntime)'
         ' func open(RuntimeConfig limits, WorkError issue) as Runtime?'),
        'extern "xworkRuntimeTaskCount" @no_raise @c_const(0) get taskCount() as c_size',
        ('extern "xl6WorkRegisterSchedule" @no_raise ' + schedule_pack +
         ' func registerSchedule(ScheduleConfig config, WorkError issue, ' + schedule_args + ') as bool'),
        ('extern "xl6WorkReplaceSchedule" @no_raise ' + schedule_pack +
         ' func replaceSchedule(ScheduleConfig config, WorkError issue, ' + schedule_args + ') as bool'),
        ('extern "xl6WorkRestoreSchedule" @no_raise @c_const(1) func restoreSchedule(ScheduleInfo info,'
         ' WorkError issue) as bool'),
        ('extern "xworkRuntimeRevertScheduleReplacement" @no_raise @c_cstr(0) func'
         ' revertScheduleReplacement(string scheduleId, uint64 currentGeneration, uint64 previousGeneration,'
         ' WorkError issue) as bool'),
        ('extern "xworkRuntimeSetScheduleEnabled" @no_raise @c_cstr(0) func setScheduleEnabled(string'
         ' scheduleId, bool enabled, WorkError issue) as bool'),
        ('extern "xworkRuntimeUnregisterSchedule" @no_raise @c_cstr(0) func unregisterSchedule(string'
         ' scheduleId, WorkError issue) as bool'),
        ('extern "xl6WorkScheduleGetInfo" @no_raise @c_cstr(0) func scheduleGetInfo(string scheduleId,'
         ' ScheduleInfo info) as bool'),
        'extern "xl6WorkScheduleAt" @no_raise func scheduleAt(c_size index, ScheduleInfo info) as bool',
        ('extern "xl6WorkTriggerSchedule" @no_raise @c_cstr(0) func triggerSchedule(string scheduleId, int64'
         ' nowUs, ScheduleClaim claim, WorkError issue) as bool'),
        ('extern "xl6WorkClaimDueSchedule" @no_raise func claimDueSchedule(int64 nowUs, ScheduleClaim claim,'
         ' WorkError issue) as ClaimStatus'),
        'extern "xworkRuntimeScheduleCount" @no_raise get scheduleCount() as c_size',
        'extern "xl6WorkArtifactGetInfo" @no_raise func artifactGetInfo(uint64 artifactId, ArtifactInfo row) as bool',
        'extern "xl6WorkArtifactAt" @no_raise func artifactAt(c_size index, ArtifactInfo row) as bool',
        'extern "xworkRuntimeReadArtifact" @no_raise func readArtifact(uint64 artifactId, uint64 offset, c_size maxBytes, ArtifactChunk output, WorkError issue) as bool',
        'extern "xworkRuntimeArtifactCount" @no_raise get artifactCount() as c_size',
        'extern "xl6WorkSetAuthorization" @no_raise @c_owned_callback(0,-1,"XL6SessionCallbackOwner",0) @c_result("owned_view") @factory(4,0,_dropAuthorization) func setMcpAuthorizationProvider(AuthorizeMcp callback) as McpAuthorization?',
        'extern "xworkRuntimeRegisterMcpServer" @no_raise @c_const(1) func registerMcpServer(McpServerConfig config, WorkError issue) as bool',
        'extern "xl6WorkMcpReplace" @no_raise @c_cstr(0) @c_const(2) func replaceMcpServersBySource(string source, McpServers servers, WorkError issue) as McpReplaceResult',
        'extern "xworkRuntimeSetMcpServerEnabled" @no_raise @c_cstr(0) func setMcpServerEnabled(string serverId, bool enabled, WorkError issue) as bool',
        'extern "xworkRuntimeDisconnectMcpServer" @no_raise @c_cstr(0) func disconnectMcpServer(string serverId, WorkError issue) as bool',
        'extern "xworkRuntimeUnregisterMcpServer" @no_raise @c_cstr(0) func unregisterMcpServer(string serverId, WorkError issue) as bool',
        'extern "xl6WorkMcpServerGetInfo" @no_raise @c_cstr(0) func mcpServerGetInfo(string serverId, McpServerInfo row) as bool',
        'extern "xl6WorkMcpRefresh" @no_raise @c_cstr(0) func refreshMcpServer(string serverId, WorkError issue, uint64 deadline) as bool',
        'extern "xl6WorkMcpDescribe" @no_raise @c_cstr(0) func mcpDescribe(string serverId, McpJson output, WorkError issue) as bool',
        'extern "xl6WorkMcpRead" @no_raise @c_cstr(0) @c_cstr(1) @c_cstr(2) func mcpRead(string serverId, string method, string paramsJson, McpJson output, WorkError issue, uint64 deadline) as bool',
        'extern "xworkRuntimeMcpServerCount" @no_raise get mcpServerCount() as c_size',
        'extern "xworkRuntimeConfigureToolRecovery" @no_raise @c_cstr(0) func configureToolRecovery(string name, bool retrySafeRead, WorkError issue) as bool',
        'extern "xl6WorkRegisterRuntime" @header("xlang_xwork_tools.h") @no_raise @c_pack(3,"XL6WorkToolText",2,5) @c_pack_field(3,"name",2,"c_string") @c_pack_field(3,"description",3,"c_string") @c_pack_field(3,"parameters",4,"c_string") @c_pack_field(3,"source",5,"c_string") @c_pack_field(3,"serialGroup",6,"c_string") func registerTool(ToolHandler handler, WorkError issue, string name, string description, string parametersJson, string? source=null, string? serialGroup=null) as bool',
        'extern "xl6WorkReplaceRuntime" @header("xlang_xwork_tools.h") @no_raise @c_cstr(0) func replaceToolsBySource(string source, ToolDefinitions definitions, WorkError issue) as ToolRemoval',
        'extern "xworkRuntimeUnregisterTool" @no_raise @c_cstr(0) func unregisterTool(string name, WorkError issue) as bool',
        ('extern "xl6WorkRuntimeConcurrencyDefault" @no_raise @c_cstr(2) @c_null(4,"const char*") func'
         ' configureToolConcurrency(ToolConcurrencyConfig config, WorkError issue, string name) as bool'),
        ('extern "xl6WorkRuntimeConcurrency" @no_raise @c_cstr(2) @c_cstr(3) func'
         ' configureToolConcurrency(ToolConcurrencyConfig config, WorkError issue, string name, string serialGroup) as bool'),
        ('extern "xl6WorkCatalog" @no_raise @c_result("owned_view") @factory(1,0,_dropToolCatalog) func'
         ' toolCatalogSnapshot() as ToolCatalog?'),
        ('extern "xl6WorkTasks" @no_raise @c_result("owned_view") @factory(3,0,_dropTaskSnapshot) func'
         ' taskSnapshot(uint64 ownerAgentId, WorkError issue) as TaskSnapshot?'),
        ('extern "xl6WorkEvents" @no_raise @c_result("owned_view") @factory(4,0,_dropEventSnapshot) func'
         ' eventSnapshot(uint64 afterEventId, c_size limit, WorkError issue) as EventSnapshot?'),
        ('extern "xl6WorkCreateTask" @no_raise @c_pack(3,"XL6WorkTaskStrings",2,4)'
         ' @c_pack_field(3,"label",2,"c_string") @c_pack_field(3,"session",3,"c_string")'
         ' @c_pack_field(3,"notify",4,"c_string") @c_pack_field(3,"schedule",5,"c_string") func'
         ' createScheduledTask(ScheduledTaskConfig config, WorkError issue, string label, string?'
         ' ownerSession=null, string? notify=null, string? scheduleId=null) as TaskCreation'),
        ('extern "xworkRuntimeStartScheduledTask" @no_raise func startScheduledTask(uint64 taskId, WorkError'
         ' issue) as bool'),
        ('extern "xworkRuntimeFinishScheduledTask" @no_raise @c_cstr(2) func finishScheduledTask(uint64'
         ' taskId, c_int result, string text, WorkError issue) as bool'),
        ('extern "xl6WorkFinishEmpty" @no_raise @c_null(3,"const char*") func finishScheduledTask(uint64'
         ' taskId, c_int result, WorkError issue) as bool'),
        ('extern "xl6WorkRestoreTask" @no_raise @c_const(1) func restoreTask(TaskInfo info, WorkError issue)'
         ' as TaskCreation'),
        'extern "xworkRuntimeCancelTask" @no_raise func cancelTask(uint64 taskId, WorkError issue) as bool',
        'extern "xworkRuntimeReleaseTask" @no_raise func releaseTask(uint64 taskId, WorkError issue) as bool',
        ('extern "xworkRuntimeReadTaskOutput" @no_raise func readTaskOutput(uint64 taskId, uint64'
         ' stdoutOffset, uint64 stderrOffset, uint64 resultOffset, c_size maxBytes, TaskOutput output,'
         ' WorkError issue) as bool'),
        ('extern "xl6WorkReadEvents" @no_raise func readTaskEvents(uint64 taskId, uint64 afterRevision,'
         ' TaskEvents output, c_size capacity, WorkError issue) as bool'),
        ('extern "xl6WorkWaitDefault" @no_raise @c_array_group(1,0,1,"size_t",1) @c_array_input(1,0,"const'
         ' uint64_t*","value") @c_null(5,"xvalue*") @c_output(7,1) func waitTasks(array<uint64> ids, int'
         ' count, c_uint mode, uint64 deadline, WorkError issue) as TaskWait'),
        ('extern "xl6WorkWait" @no_raise @c_array_group(1,0,1,"size_t",1) @c_array_input(1,0,"const'
         ' uint64_t*","value") @c_output(7,1) func waitTasks(array<uint64> ids, int count, c_uint mode, uint64'
         ' deadline, CancellationToken token, WorkError issue) as TaskWait'),
        ('extern "xl6WorkRetainRuntime" @no_raise @c_result("owned_view") @factory(1,0,_dropRuntime) func'
         ' retain() as Runtime?'),
        close,
        'end',
        ('extern "xworkToolCatalogRelease" @header("xlang_xwork_data.h") @no_raise func'
         ' _dropToolCatalog(ToolCatalog value)'),
        ('export extern "xwork_tool_catalog*" class ToolCatalog @header("xlang_xwork_data.h")'
         ' @lifetime("owned") @policy("xl6WorkToolCatalogPolicy")'),
        'native point handle',
        'extern "xl6WorkCatalogToolAt" @no_raise func toolAt(c_size index, ToolInfo row) as bool',
        'extern "xworkToolCatalogGeneration" @no_raise @c_const(0) get generation() as uint64',
        'extern "xworkToolCatalogCount" @no_raise @c_const(0) get count() as c_size',
        ('extern "xl6WorkRetainToolCatalog" @no_raise @c_result("owned_view") @factory(1,0,_dropToolCatalog)'
         ' func retain() as ToolCatalog?'),
        close,
        'end',
        'export extern "XL6WorkTaskStatus" struct TaskStatus @header("xlang_xwork_data.h")',
        'bool ok',
        'uint64 taskId',
        'c_uint kind',
        'c_uint state',
        'uint64 revision',
        'end',
        'export extern "XL6WorkEventSummary" struct EventSummary @header("xlang_xwork_data.h")',
        'bool ok',
        'uint64 eventId',
        'c_uint kind',
        'uint64 taskId',
        'c_uint taskEvent',
        'c_uint taskKind',
        'c_uint taskState',
        'uint64 taskRevision',
        'end',
        ('extern "xworkTaskSnapshotRelease" @header("xlang_xwork_data.h") @no_raise func'
         ' _dropTaskSnapshot(TaskSnapshot value)'),
        ('export extern "xwork_task_snapshot*" class TaskSnapshot @header("xlang_xwork_data.h")'
         ' @lifetime("owned") @policy("xl6WorkTaskSnapshotPolicy")'),
        'native point handle',
        'extern "xworkTaskSnapshotCount" @no_raise @c_const(0) get count() as c_size',
        ('extern "xworkTaskSnapshotStopRequested" @no_raise @c_const(0) func stopRequested(uint64 taskId) as'
         ' bool'),
        'extern "xl6WorkTaskStatusAt" @no_raise @c_const(0) func statusAt(c_size index) as TaskStatus',
        'extern "xl6WorkTaskStatusOf" @no_raise @c_const(0) func statusOf(uint64 taskId) as TaskStatus',
        'extern "xl6WorkTaskAt" @no_raise func taskAt(c_size index, TaskInfo output) as bool',
        'extern "xl6WorkFind" @no_raise func find(uint64 taskId, TaskInfo output) as bool',
        ('extern "xl6WorkRetainTaskSnapshot" @no_raise @c_result("owned_view")'
         ' @factory(1,0,_dropTaskSnapshot) func retain() as TaskSnapshot?'),
        close,
        'end',
        ('extern "xl6WorkDropEvent" @header("xlang_xwork_data.h") @no_raise @nonblocking'
         ' @c_result("local_drop") func _dropEvent(RuntimeEvent output)'),
        ('export extern "XL6WorkEvent*" class RuntimeEvent @header("xlang_xwork_data.h") @lifetime("owned")'
         ' @policy("xl6WorkEventPolicy")'),
        'native point handle',
        ('static extern "xl6WorkEventInit" @no_raise @c_result("owned_view") @factory(0,_dropEvent)'
         ' @c_inplace("XL6WorkEvent") func open() as RuntimeEvent'),
        'extern "xl6WorkEventHasText" @no_raise @c_const(0) get hasText() as bool',
        ('extern "xl6WorkEventText" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"bytes") func'
         ' textBytes() as bytes'),
        *getters("Event",
                 "kind=c_uint agentTurn=uint64 agentDepth=c_uint delegationId=uint64 parentAgentTurn=uint64"
                 " textLength=c_size toolName=string? toolCallId=string? artifactPath=string? model=string?"
                 " providerRequestId=string? providerCode=string? providerMessage=string? finishReason=string?"
                 " requestFingerprint=string? messageCount=c_size toolDefinitionCount=c_size"
                 " responseToolCallCount=c_size maxOutputTokens=c_uint httpStatus=c_uint modelErrorCode=c_uint"
                 " success=bool compactionAttempt=c_uint parentRunId=uint64 schemaVersion=c_uint eventId=uint64"
                 " occurredAtUs=int64 agentId=uint64 runId=uint64 taskId=uint64 artifactId=uint64 effects=uint64"
                 " effectApplied=bool textTruncated=bool metadataTruncated=bool originalTextLength=c_size"
                 " taskEvent=c_uint taskKind=c_uint taskState=c_uint taskRevision=uint64 recoveryAction=c_uint"
                 " recoveryAutomatic=bool recoveryUncertain=bool userMessageSequence=uint64"),
        'extern "xl6WorkEventStats" @no_raise @c_const(0) func copyStats(sessions.SessionStats output)',
        ('extern "xl6WorkEventQuality" @no_raise @c_const(0) func copyQuality(sessions.CompactionQuality'
         ' output)'),
        'extern "xl6WorkEventUsage" @no_raise @c_const(0) get usage() as xllm.Usage',
        *getters("Event",
                 "diagnosticAttemptCount=c_uint diagnosticMaxAttempts=c_uint diagnosticRetryAfterMs=c_uint"
                 " diagnosticRetryable=bool diagnosticRetryExhausted=bool diagnosticResponseStarted=bool"
                 " diagnosticModelDataDelivered=bool diagnosticReusedConnection=bool diagnosticContextAttached=bool"
                 " diagnosticToolCallDropped=bool diagnosticOpenDraft=bool diagnosticTransportStatus=c_int diagnosticSystemError=c_int"
                 " diagnosticStartedMs=uint64 diagnosticConnectedMs=uint64 diagnosticRequestSentMs=uint64"
                 " diagnosticFirstByteMs=uint64 diagnosticFirstTokenMs=uint64 diagnosticHeadersMs=uint64"
                 " diagnosticCompletedMs=uint64 diagnosticConnectDurationMs=uint64"
                 " diagnosticTimeToFirstByteMs=uint64 diagnosticTransferDurationMs=uint64"
                 " diagnosticTotalDurationMs=uint64 diagnosticRequestBytes=uint64 diagnosticResponseBodyBytes=uint64"
                 " diagnosticContextDeadlineMs=uint64 diagnosticEffectiveTimeoutMs=uint64"
                 " diagnosticTransportError=string diagnosticTransportPhase=string diagnosticContextStatus=string"
                 " diagnosticDialect=string diagnosticIdempotencyKeyPresent=bool"
                 " diagnosticLastProgressKind=c_uchar diagnosticResponseStatus=c_ushort diagnosticLastProgressMs=c_uint"),
        close,
        'end',
        ('extern "xworkEventSnapshotRelease" @header("xlang_xwork_data.h") @no_raise func'
         ' _dropEventSnapshot(EventSnapshot value)'),
        ('export extern "xwork_event_snapshot*" class EventSnapshot @header("xlang_xwork_data.h")'
         ' @lifetime("owned") @policy("xl6WorkEventSnapshotPolicy")'),
        'native point handle',
        'extern "xl6WorkEventSummaryAt" @no_raise @c_const(0) func summaryAt(c_size index) as EventSummary',
        'extern "xl6WorkEventAt" @no_raise func at(c_size index, RuntimeEvent output) as bool',
        'extern "xworkEventSnapshotCount" @no_raise @c_const(0) get count() as c_size',
        'extern "xworkEventSnapshotNextCursor" @no_raise @c_const(0) get nextCursor() as uint64',
        'extern "xworkEventSnapshotLatestId" @no_raise @c_const(0) get latestId() as uint64',
        'extern "xworkEventSnapshotDroppedCount" @no_raise @c_const(0) get droppedCount() as uint64',
        'extern "xworkEventSnapshotHistoryLost" @no_raise @c_const(0) get historyLost() as bool',
        ('extern "xl6WorkRetainEventSnapshot" @no_raise @c_result("owned_view")'
         ' @factory(1,0,_dropEventSnapshot) func retain() as EventSnapshot?'),
        close,
        'end',
        'extern "xworkToolOutputUnit" @header("xlang_xwork_output.h") @no_raise @nonblocking @c_result("local_drop") func _dropToolOutput(ToolOutput value)',
        'export extern "xwork_tool_output*" class ToolOutput @header("xlang_xwork_output.h") @lifetime("owned") @policy("xl6WorkToolOutputPolicy")',
        'native point handle',
        'static extern "xworkToolOutputInit" @no_raise @c_result("owned_view") @factory(0,_dropToolOutput) @c_inplace("xwork_tool_output") func open() as ToolOutput',
        'extern "xl6WorkResetToolOutput" @no_raise func reset()',
        'extern "xworkToolOutputSet" @no_raise @c_cstr(1) func set(bool success, string content) as bool',
        'extern "xl6WorkSetEmptyContent" @no_raise @c_null(2,"const char*") func set(bool success) as bool',
        'extern "xl6WorkToolSetImage" @no_raise @c_span(0,"const uint8_t*","size_t") @c_cstr(1) func setImage(bytes data, string mime) as bool',
        'extern "bSuccess" @c_field get success() as bool',
        'extern "sContent" @c_field @c_result("cstring") get content() as string?',
        'extern "iImageSize" @c_field get imageSize() as c_size',
        'extern "xl6WorkToolImage" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"bytes") func imageBytes() as bytes',
        'extern "xl6WorkToolMime" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"text") get imageMime() as string',
        'extern "xl6WorkToolMimeBytes" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"bytes") func imageMimeBytes() as bytes',
        close,
        'end',
        'extern "xworkFileScopeRelease" @header("xlang_xwork_output.h") @no_raise func _dropFileScope(FileScope value)',
        'export extern "xwork_file_scope*" class FileScope @header("xlang_xwork_output.h") @lifetime("owned") @policy("xl6WorkFileScopePolicy")',
        'native point handle',
        'static extern "xl6WorkFileScope" @no_raise @c_result("owned_view") @factory(1,0,_dropFileScope) func open(bool allowExternal) as FileScope?',
        'extern "xl6WorkHoldScope" @no_raise @c_result("owned_view") @factory(1,0,_dropFileScope) func retain() as FileScope?',
        'extern "xworkFileScopeExternal" @no_raise @c_const(0) get external() as bool',
        'extern "xworkFileScopeSetExternal" @no_raise func setExternal(bool allow)',
        close,
        'end',
        'extern "xworkArtifactStoreRelease" @header("xlang_xwork_output.h") @no_raise func _dropArtifactStore(ArtifactStore value)',
        'export extern "xwork_artifact_store*" class ArtifactStore @header("xlang_xwork_output.h") @lifetime("owned") @policy("xl6WorkArtifactStorePolicy")',
        'native point handle',
        'static extern "xl6WorkOpenStore" @no_raise @c_result("owned_view") @factory(2,0,_dropArtifactStore) func open(FileRoot directory, WorkError issue) as ArtifactStore?',
        'extern "xl6WorkHoldStore" @no_raise @c_result("owned_view") @factory(1,0,_dropArtifactStore) func retain() as ArtifactStore?',
        close,
        'end',
        'extern "xl6WorkDropProcessOptions" @header("xlang_xwork_output.h") @no_raise @nonblocking @c_result("local_drop") func _dropProcessOptions(ProcessOptions value)',
        'export extern "xwork_process_output_options*" class ProcessOptions @header("xlang_xwork_output.h") @lifetime("owned") @policy("xl6WorkProcessOptionsPolicy")',
        'native point handle',
        'static extern "xworkProcessOutputOptionsInit" @no_raise @c_result("owned_view") @factory(0,_dropProcessOptions) @c_inplace("xwork_process_output_options") func open() as ProcessOptions',
        'extern "Size" @c_field get size() as c_uint',
        'extern "InlineBytes" @c_field get inlineBytes() as c_size',
        'extern "InlineBytes" @c_field let inlineBytes(c_size value)',
        'extern "MaxBytes" @c_field get maxBytes() as uint64',
        'extern "MaxBytes" @c_field let maxBytes(uint64 value)',
        'extern "FilesFromStart" @c_field get filesFromStart() as bool',
        'extern "FilesFromStart" @c_field let filesFromStart(bool value)',
        'extern "MergeStderr" @c_field get mergeStderr() as bool',
        'extern "MergeStderr" @c_field let mergeStderr(bool value)',
        'extern "StoreBytes" @c_field get storeBytes() as uint64',
        'extern "StoreBytes" @c_field let storeBytes(uint64 value)',
        'extern "MaxAgeSeconds" @c_field get maxAgeSeconds() as uint64',
        'extern "MaxAgeSeconds" @c_field let maxAgeSeconds(uint64 value)',
        'extern "FoldWarnings" @c_field get foldWarnings() as bool',
        'extern "FoldWarnings" @c_field let foldWarnings(bool value)',
        'extern "DisableAutoSave" @c_field get disableAutoSave() as bool',
        'extern "DisableAutoSave" @c_field let disableAutoSave(bool value)',
        close,
        'end',
        'extern "xworkProcessOutputDestroy" @header("xlang_xwork_output.h") @no_raise func _dropProcessOutput(ProcessOutput value)',
        'export extern "xwork_process_output*" class ProcessOutput @header("xlang_xwork_output.h") @lifetime("owned") @policy("xl6WorkProcessOutputPolicy")',
        'native point handle',
        'static extern "xl6WorkProcessOpenDefault" @no_raise @c_pack(2,"XL6WorkOutputFiles",2,2) @c_pack_field(2,"stdoutPath",2,"c_string") @c_pack_field(2,"stderrPath",3,"c_string") @c_result("owned_view") @factory(3,0,_dropProcessOutput) func open(ProcessOptions options, WorkError issue, string? stdoutPath=null, string? stderrPath=null) as ProcessOutput?',
        'static extern "xl6WorkProcessOpen" @no_raise @c_pack(3,"XL6WorkOutputFiles",3,2) @c_pack_field(3,"stdoutPath",3,"c_string") @c_pack_field(3,"stderrPath",4,"c_string") @c_result("owned_view") @factory(4,0,_dropProcessOutput) func open(ProcessOptions options, WorkError issue, FileRoot directory, string? stdoutPath=null, string? stderrPath=null) as ProcessOutput?',
        'static extern "xl6WorkProcessCollect" @no_raise func collect(FileRoot directory, uint64 maxBytes, uint64 maxAgeSeconds) as bool',
        'extern "xl6WorkProcessWrite" @no_raise @c_span(1,"const void*","size_t") func write(bool stderr, bytes data) as bool',
        'extern "xworkProcessOutputFinish" @no_raise func finish()',
        'extern "xl6WorkProcessSnapshot" @no_raise @c_result("owned_view") @factory(2,0,_dropOutputSnapshot) func snapshot(bool includeText) as OutputSnapshot?',
        'extern "xl6WorkProcessPreview" @no_raise @c_result("owned_view") @factory(2,0,_dropOutputSnapshot) func preview(bool preferStderr) as OutputSnapshot?',
        close,
        'end',
        'extern "xrtValueRelease" @header("xlang_xwork_output.h") @no_raise func _dropOutputSnapshot(OutputSnapshot value)',
        'export extern "xvalue*" class OutputSnapshot @header("xlang_xwork_output.h") @lifetime("owned") @policy("xl6WorkOutputSnapshotPolicy")',
        'native point handle',
        'extern "xl6WorkProcessComplete" @no_raise @c_const(0) get complete() as bool',
        'extern "xl6WorkProcessStderrMerged" @no_raise @c_const(0) get stderrMerged() as bool',
        'extern "xl6WorkProcessOutputError" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"text") get outputError() as string',
        'extern "xl6WorkProcessSystemCode" @no_raise @c_const(0) get systemCode() as uint64',
        'extern "xl6WorkProcessStdoutBytes" @no_raise @c_const(0) get stdoutBytes() as uint64',
        'extern "xl6WorkProcessStdoutSavedBytes" @no_raise @c_const(0) get stdoutSavedBytes() as uint64',
        'extern "xl6WorkProcessStdoutComplete" @no_raise @c_const(0) get stdoutComplete() as bool',
        'extern "xl6WorkProcessStdoutPreviewOmitted" @no_raise @c_const(0) get stdoutPreviewOmitted() as bool',
        'extern "xl6WorkProcessStdoutPath" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"text") get stdoutPath() as string',
        'extern "xl6WorkProcessStdoutNativePath" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"text") get stdoutNativePath() as string',
        'extern "xl6WorkProcessStdoutText" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"text") get stdoutText() as string?',
        'extern "xl6WorkProcessStderrBytes" @no_raise @c_const(0) get stderrBytes() as uint64',
        'extern "xl6WorkProcessStderrSavedBytes" @no_raise @c_const(0) get stderrSavedBytes() as uint64',
        'extern "xl6WorkProcessStderrComplete" @no_raise @c_const(0) get stderrComplete() as bool',
        'extern "xl6WorkProcessStderrPreviewOmitted" @no_raise @c_const(0) get stderrPreviewOmitted() as bool',
        'extern "xl6WorkProcessStderrPath" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"text") get stderrPath() as string',
        'extern "xl6WorkProcessStderrNativePath" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"text") get stderrNativePath() as string',
        'extern "xl6WorkProcessStderrText" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"text") get stderrText() as string?',
        close,
        'end',
        'export extern "XL6WorkRemoval" struct ToolRemoval @header("xlang_xwork_catalog.h")',
        'bool ok',
        'c_size removed',
        'end',
        'export extern "XL6WorkWatchdog" struct WatchdogDigest @header("xlang_xwork_catalog.h")',
        'bool ok',
        'bool shouldWake',
        'uint64 nextWakeMs',
        'c_size runningTasks',
        'c_size stalledTasks',
        'c_size uncollectedNotices',
        'end',
        'extern "xl6WorkDropProcessOwner" @header("xlang_xwork_agent.h") @no_raise func _dropProcessOwner(ProcessOwner value)',
        'export extern "XL6WorkProcessOwner*" class ProcessOwner @header("xlang_xwork_agent.h") @lifetime("owned") @policy("xl6WorkProcessOwnerPolicy")',
        'native point handle',
        'static extern "xl6WorkNewProcessOwner" @no_raise @c_result("owned_view") @factory(1,0,_dropProcessOwner) func open(c_uint limit) as ProcessOwner',
        'extern "limit" @c_field get limit() as c_uint',
        'extern "xl6WorkProcessActive" @no_raise @c_const(0) get active() as c_uint',
        'extern "xl6WorkProcessAcquired" @no_raise @c_const(0) get acquired() as uint64',
        'extern "xl6WorkProcessReleased" @no_raise @c_const(0) get released() as uint64',
        close,
        'end',
        'extern "xl6WorkDropRequestToken" @header("xlang_xwork_tools.h") @no_raise @nonblocking @c_result("local_drop") func _dropRequestToken(ToolRequestToken value)',
        'export extern "xwork_tool_request_token*" class ToolRequestToken @header("xlang_xwork_tools.h") @lifetime("owned") @policy("xl6WorkRequestTokenPolicy")',
        'native point handle',
        'static extern "xworkToolRequestTokenInit" @no_raise @c_result("owned_view") @factory(0,_dropRequestToken) @c_inplace("xwork_tool_request_token") func open() as ToolRequestToken',
        'extern "uSize" @c_field get size() as c_uint',
        'extern "uAbiVersion" @c_field get abiVersion() as c_uint',
        'extern "xl6WorkTokenId" @no_raise @c_const(0) @c_result("cstring") get id() as string',
        'extern "iCreatedAt" @c_field get createdAt() as int64',
        'extern "bPersistent" @c_field get persistent() as bool',
        'extern "bRecovered" @c_field get recovered() as bool',
        close,
        'end',
        'export extern "const XL6WorkInvocation*" class ToolInvocation @header("xlang_xwork_tools.h") @lifetime("callback")',
        'native point handle',
        'extern "arguments" @c_field @c_result("cstring") get argumentsJson() as string',
        'extern "xl6WorkInvokeWorkspaceRoot" @no_raise @c_result("cstring") get workspaceRoot() as string?',
        'extern "xl6WorkInvokeToolName" @no_raise @c_result("cstring") get toolName() as string',
        'extern "xl6WorkInvokeToolCallId" @no_raise @c_result("cstring") get toolCallId() as string?',
        'extern "xl6WorkInvokeEffects" @no_raise get effects() as uint64',
        'extern "xl6WorkInvokeAgentTurn" @no_raise get agentTurn() as uint64',
        'extern "xl6WorkInvokeAgentId" @no_raise get agentId() as uint64',
        'extern "xl6WorkInvokeRunId" @no_raise get runId() as uint64',
        'extern "xl6WorkInvokeCatalogGeneration" @no_raise get catalogGeneration() as uint64',
        'extern "xl6WorkInvokeDeadline" @no_raise get deadline() as uint64',
        'end',
        'export extern "xwork_permission_resource_writer*" class PermissionResourceWriter @header("xlang_xwork_tools.h") @lifetime("callback")',
        'native point handle',
        'extern "xworkPermissionResourceWriterAdd" @no_raise @c_cstr(2) func add(c_uint kind, c_uint access, string resource) as bool',
        'end',
        'export extern "XL6WorkResultWriter*" class ToolResultWriter @header("xlang_xwork_tools.h") @lifetime("callback")',
        'native point handle',
        'extern "xl6WorkResultSuccess" @no_raise func setSuccess(bool success) as bool',
        'extern "xl6WorkResultWrite" @no_raise @c_text_view(0) func write(string text) as bool',
        'extern "xl6WorkResultText" @no_raise @c_cstr(0) func writeText(string text) as bool',
        'extern "xl6WorkResultPreview" @no_raise @c_cstr(0) func setPreview(string text) as bool',
        'extern "xl6WorkResultSkill" @no_raise @c_cstr(0) @c_cstr(1) func markSkill(string name, string arguments) as bool',
        'extern "xl6WorkResultImage" @no_raise @c_span(0,"const uint8_t*","size_t") @c_cstr(1) func setImage(bytes data, string mime) as bool',
        'extern "xl6WorkPrepareRequest" @no_raise @c_cstr(0) func prepareRequest(string scope, ToolRequestToken token, WorkError issue) as bool',
        'extern "xl6WorkSaveArtifact" @no_raise @c_text_view(0) @c_cstr(1) func saveArtifact(string text, string mediaType, WorkError issue) as uint64',
        'end',
        'export typedef ExecuteTool = func(ToolInvocation, ToolResultWriter) as c_int',
        'export typedef DescribePermissions = func(ToolInvocation, PermissionResourceWriter) as c_int',
        'extern "xl6WorkDropHandler" @header("xlang_xwork_tools.h") @no_raise func _dropHandler(ToolHandler value)',
        'export extern "XL6WorkHandler*" class ToolHandler @header("xlang_xwork_tools.h") @lifetime("owned") @policy("xl6WorkHandlerPolicy")',
        'native point handle',
        'static extern "xl6WorkNewHandler" @no_raise @c_pack(0,"XL6WorkCallbacks",0,2) @c_pack_callback_group(0,"user",1,"optional") @c_pack_field(0,"execute",0,"owned_callback") @c_pack_field(0,"describe",1,"owned_callback") @c_owned_callback(0,-1,"XL6SessionCallbackOwner",-1) @c_owned_callback(1,-1,"XL6SessionCallbackOwner",-1) @c_result("owned_view") @factory(2,0,_dropHandler) func open(ExecuteTool execute, DescribePermissions? describe=null) as ToolHandler',
        'extern "effects" @c_field get effects() as uint64',
        'extern "effects" @c_field let effects(uint64 value)',
        'extern "strict" @c_field get strict() as bool',
        'extern "strict" @c_field let strict(bool value)',
        'extern "maxResultBytes" @c_field get maxResultBytes() as c_size',
        'extern "maxResultBytes" @c_field let maxResultBytes(c_size value)',
        close,
        'end',
        'extern "xl6WorkDropDefinitions" @header("xlang_xwork_tools.h") @no_raise @nonblocking @c_result("local_drop") func _dropDefinitions(ToolDefinitions value)',
        'export extern "XL6WorkDefinitions*" class ToolDefinitions @header("xlang_xwork_tools.h") @lifetime("owned") @policy("xl6WorkDefinitionsPolicy")',
        'native point handle',
        'static extern "xl6WorkInitDefinitions" @no_raise @c_result("owned_view") @factory(0,_dropDefinitions) @c_inplace("XL6WorkDefinitions") func open() as ToolDefinitions',
        'extern "count" @c_field get count() as c_size',
        'extern "xl6WorkAddDefinition" @no_raise @c_pack(2,"XL6WorkToolText",1,4) @c_pack_field(2,"name",1,"c_string") @c_pack_field(2,"description",2,"c_string") @c_pack_field(2,"parameters",3,"c_string") @c_pack_field(2,"serialGroup",4,"c_string") func add(ToolHandler handler, string name, string description, string parametersJson, string? serialGroup=null) as bool',
        close,
        'end',
        'extern "xl6WorkDropExecutor" @header("xlang_xwork_async.h") @no_raise func _dropExecutor(Executor value)',
        'export extern "XL6WorkExecutor*" class Executor @header("xlang_xwork_async.h") @lifetime("owned") @policy("xl6WorkExecutorPolicy")',
        'native point handle',
        'static extern "xl6WorkBindExecutor" @no_raise @c_control(0) @c_result("owned_view") @factory(2,0,_dropExecutor) func bind(Agent agent, WorkError issue) as Executor?',
        'extern "xl6WorkExecutorCopyTools" @no_raise func copyTools(xllm.Request output, WorkError issue) as bool',
        'extern "xl6WorkExecutorExecute" @no_raise @c_cstr(0) @c_cstr(1) @c_cstr(2) func execute(string id, string name, string argumentsJson, uint64 turn, WorkError issue, uint64 round=1, uint64 deadline=0) as bool',
        'extern "xl6WorkExecutorSuccess" @no_raise @c_const(0) get success() as bool',
        'extern "xl6WorkExecutorApplied" @no_raise @c_const(0) get effectApplied() as bool',
        'extern "xl6WorkExecutorContent" @no_raise @c_const(0) @c_result("cstring") get content() as string?',
        'extern "xl6WorkExecutorMime" @no_raise @c_const(0) @c_result("cstring") get imageMime() as string?',
        'extern "xl6WorkExecutorImage" @no_raise @c_const(0) @c_output(1) @c_output_view(1,"bytes") func imageBytes() as bytes',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func unbind()',
        close,
        'end',
        'extern "xl6WorkDropRunConfig" @header("xlang_xwork_async.h") @no_raise @nonblocking @c_result("local_drop") func _dropRunConfig(RunConfig value)',
        'export extern "xwork_run_config*" class RunConfig @header("xlang_xwork_async.h") @lifetime("owned") @policy("xl6WorkRunConfigPolicy")',
        'native point handle',
        'static extern "xworkRunConfigInit" @no_raise @c_result("owned_view") @factory(0,_dropRunConfig) @c_inplace("xwork_run_config") func open() as RunConfig',
        'extern "bResume" @c_field get resume() as bool',
        'extern "bResume" @c_field let resume(bool value)',
        'extern "uDeadline" @c_field get deadline() as uint64',
        'extern "uDeadline" @c_field let deadline(uint64 value)',
        close,
        'end',
        'extern "xl6WorkDropRunInfo" @header("xlang_xwork_async.h") @no_raise @nonblocking @c_result("local_drop") func _dropRunInfo(RunInfo value)',
        'export extern "xwork_run_info*" class RunInfo @header("xlang_xwork_async.h") @lifetime("owned") @policy("xl6WorkRunInfoPolicy")',
        'native point handle',
        'static extern "xworkRunInfoInit" @no_raise @c_result("owned_view") @factory(0,_dropRunInfo) @c_inplace("xwork_run_info") func open() as RunInfo',
        'extern "uRunId" @c_field get runId() as uint64',
        'extern "eState" @c_field get state() as c_uint',
        'extern "eResult" @c_field get result() as c_int',
        'extern "uCreatedUs" @c_field get createdUs() as uint64',
        'extern "uStartedUs" @c_field get startedUs() as uint64',
        'extern "uEndedUs" @c_field get endedUs() as uint64',
        'extern "bResume" @c_field get resume() as bool',
        close,
        'end',
        'extern "xl6WorkDropRun" @header("xlang_xwork_async.h") @no_raise func _dropRun(Run value)',
        'export extern "XL6WorkRun*" class Run @header("xlang_xwork_async.h") @lifetime("owned") @policy("xl6WorkRunPolicy")',
        'native point handle',
        'static extern "xl6WorkOpenRun" @no_raise @c_control(0) @c_const(1) @c_cstr(3) @c_result("owned_view") @factory(4,0,_dropRun) func open(Agent agent, RunConfig config, WorkError issue, string prompt="") as Run?',
        'static extern "xl6WorkOpenResumeRun" @no_raise @c_control(0) @c_const(1) @c_const(2) @c_result("owned_view") @factory(4,0,_dropRun) func open(Agent agent, RunConfig config, ResumeOptions options, WorkError issue) as Run?',
        'static extern "xl6WorkOpenMessageRun" @no_raise @c_control(0) @c_const(1) @c_const(2) @c_cstr(4) @c_result("owned_view") @factory(5,0,_dropRun) func openWithUserMessage(Agent agent, RunConfig config, xllm.Message message, WorkError issue, string prompt) as Run?',
        'extern "xl6WorkStartRun" @no_raise func start(WorkError issue) as bool',
        'extern "xl6WorkWaitRun" @no_raise func wait(uint64 deadline, RunResult result, WorkError issue) as c_int',
        'extern "xl6WorkCancelRun" @no_raise func cancel() as bool',
        'extern "xl6WorkGetRunInfo" @no_raise func getInfo(RunInfo output) as bool',
        close,
        'end',
        'extern "xl6WorkDropNotices" @header("xlang_xwork_run.h") @no_raise @nonblocking @c_result("local_drop") func _dropTaskNotices(TaskNotices value)',
        'export extern "XL6WorkTaskNotices*" class TaskNotices @header("xlang_xwork_run.h") @lifetime("owned") @policy("xl6WorkTaskNoticesPolicy")',
        'native point handle',
        'static extern "xl6WorkNoticesInit" @no_raise @c_result("owned_view") @factory(0,_dropTaskNotices) @c_inplace("XL6WorkTaskNotices") func open() as TaskNotices',
        'extern "count" @c_field get count() as c_size',
        'extern "textComplete" @c_field get textComplete() as bool',
        'extern "xl6WorkNoticeTaskId" @no_raise @c_const(0) func taskId(c_size index) as uint64',
        'extern "xl6WorkNoticeKind" @no_raise @c_const(0) func kind(c_size index) as c_uint',
        'extern "xl6WorkNoticeExitCode" @no_raise @c_const(0) func exitCode(c_size index) as c_int',
        'extern "xl6WorkNoticeExitedCleanly" @no_raise @c_const(0) func exitedCleanly(c_size index) as bool',
        'extern "xl6WorkNoticeNotify" @no_raise @c_const(0) @c_result("cstring") func notify(c_size index) as string?',
        'extern "xl6WorkNoticePreview" @no_raise @c_const(0) @c_result("cstring") func preview(c_size index) as string?',
        close,
        'end',
        'extern "xworkRunResultUnit" @header("xlang_xwork_run.h") @no_raise @nonblocking @c_result("local_drop") func _dropRunResult(RunResult value)',
        'export extern "xwork_run_result*" class RunResult @header("xlang_xwork_run.h") @lifetime("owned") @policy("xl6WorkRunResultPolicy")',
        'native point handle',
        'static extern "xl6WorkRunResultInit" @no_raise @c_result("owned_view") @factory(0,_dropRunResult) @c_inplace("xwork_run_result") func open() as RunResult',
        'extern "sFinalText" @c_field @c_result("cstring") get finalText() as string?',
        'extern "uAgentTurns" @c_field get agentTurns() as uint64',
        'extern "uModelCalls" @c_field get modelCalls() as uint64',
        'extern "uModelRetries" @c_field get modelRetries() as uint64',
        'extern "uStreamRetries" @c_field get streamRetries() as uint64',
        'extern "uToolCalls" @c_field get toolCalls() as uint64',
        'extern "uCompactions" @c_field get compactions() as uint64',
        'extern "uRejectedCompactionSummaries" @c_field get rejectedCompactionSummaries() as uint64',
        'extern "uAgentDepth" @c_field get agentDepth() as c_uint',
        'extern "uDelegationId" @c_field get delegationId() as uint64',
        'extern "xl6WorkRunUsage" @no_raise @c_const(0) get lastUsage() as xllm.Usage',
        'extern "xl6WorkRunStats" @no_raise @c_const(0) func copyStats(sessions.SessionStats output)',
        close,
        'end',
        'extern "xl6WorkDropRecoveryDecision" @header("xlang_xwork_run.h") @no_raise @nonblocking @c_result("local_drop") func _dropRecoveryDecision(RecoveryDecision value)',
        'export extern "xwork_recovery_decision*" class RecoveryDecision @header("xlang_xwork_run.h") @lifetime("owned") @policy("xl6WorkRecoveryDecisionPolicy")',
        'native point handle',
        'static extern "xworkRecoveryDecisionInit" @no_raise @c_result("owned_view") @factory(0,_dropRecoveryDecision) @c_inplace("xwork_recovery_decision") func open() as RecoveryDecision',
        'extern "eAction" @c_field get action() as c_uint',
        'extern "eAction" @c_field let action(c_uint value)',
        close,
        'end',
        'extern "xl6WorkDropResumeOptions" @header("xlang_xwork_run.h") @no_raise @nonblocking @c_result("local_drop") func _dropResumeOptions(ResumeOptions value)',
        'export extern "XL6WorkResumeOptions*" class ResumeOptions @header("xlang_xwork_run.h") @lifetime("owned") @policy("xl6WorkResumeOptionsPolicy")',
        'native point handle',
        'static extern "xl6WorkResumeOptionsInit" @no_raise @c_result("owned_view") @factory(0,_dropResumeOptions) @c_inplace("XL6WorkResumeOptions") func open() as ResumeOptions',
        'extern "xl6WorkResumeCount" @no_raise @c_const(0) get count() as c_size',
        'extern "xl6WorkAddDecision" @no_raise @c_const(1) @c_cstr(1) func add(RecoveryDecision decision, string toolCallId) as bool',
        close,
        'end',
        'extern "xl6WorkDropReadOnlySubagentConfig" @header("xlang_xwork_run.h") @no_raise @nonblocking @c_result("local_drop") func _dropReadOnlySubagentConfig(ReadOnlySubagentConfig value)',
        'export extern "xwork_readonly_subagent_config*" class ReadOnlySubagentConfig @header("xlang_xwork_run.h") @lifetime("owned") @policy("xl6WorkReadOnlySubagentConfigPolicy")',
        'native point handle',
        'static extern "xworkReadOnlySubagentConfigInit" @no_raise @c_result("owned_view") @factory(0,_dropReadOnlySubagentConfig) @c_inplace("xwork_readonly_subagent_config") func open() as ReadOnlySubagentConfig',
        'extern "uParentAgentTurn" @c_field get parentAgentTurn() as uint64',
        'extern "uParentAgentTurn" @c_field let parentAgentTurn(uint64 value)',
        'extern "uTimeoutMs" @c_field get timeoutMs() as c_uint',
        'extern "uTimeoutMs" @c_field let timeoutMs(c_uint value)',
        'extern "uMaxAgentTurns" @c_field get maxAgentTurns() as c_uint',
        'extern "uMaxAgentTurns" @c_field let maxAgentTurns(c_uint value)',
        'extern "uMaxOutputTokens" @c_field get maxOutputTokens() as c_uint',
        'extern "uMaxOutputTokens" @c_field let maxOutputTokens(c_uint value)',
        'extern "iMaxFinalBytes" @c_field get maxFinalBytes() as c_size',
        'extern "iMaxFinalBytes" @c_field let maxFinalBytes(c_size value)',
        close,
        'end',
        'extern "xl6WorkDropRecoveryInfo" @header("xlang_xwork_recovery.h") @no_raise @nonblocking @c_result("local_drop") func _dropRecoveryCallInfo(RecoveryCallInfo value)',
        'export extern "XL6WorkRecoveryInfo*" class RecoveryCallInfo @header("xlang_xwork_recovery.h") @lifetime("owned") @policy("xl6WorkRecoveryInfoPolicy")',
        'native point handle',
        'static extern "xl6WorkRecoveryInfoInit" @no_raise @c_result("owned_view") @factory(0,_dropRecoveryCallInfo) @c_inplace("XL6WorkRecoveryInfo") func open() as RecoveryCallInfo',
        'extern "xl6WorkRecoveryTurn" @no_raise @c_const(0) get turn() as uint64',
        'extern "xl6WorkRecoveryCatalogGeneration" @no_raise @c_const(0) get catalogGeneration() as uint64',
        'extern "xl6WorkRecoveryToolCallId" @no_raise @c_const(0) @c_result("cstring") get toolCallId() as string?',
        'extern "xl6WorkRecoveryToolName" @no_raise @c_const(0) @c_result("cstring") get toolName() as string?',
        'extern "xl6WorkRecoveryArgumentsJson" @no_raise @c_const(0) @c_result("cstring") get argumentsJson() as string?',
        'extern "xl6WorkRecoveryEffects" @no_raise @c_const(0) get effects() as uint64',
        'extern "xl6WorkRecoveryToolAvailable" @no_raise @c_const(0) get toolAvailable() as bool',
        'extern "xl6WorkRecoveryAutomaticRetrySafe" @no_raise @c_const(0) get automaticRetrySafe() as bool',
        'extern "xl6WorkRecoveryAssistantSequence" @no_raise @c_const(0) get assistantSequence() as uint64',
        'extern "xl6WorkRecoveryIssuedWindow" @no_raise @c_const(0) get issuedWindow() as uint64',
        'extern "xl6WorkExecutionId" @no_raise @c_const(0) @c_result("cstring") get executionId() as string?',
        'extern "xl6WorkRecoveryResultSaved" @no_raise @c_const(0) get resultSaved() as bool',
        'extern "xl6WorkIdentify" @no_raise @c_const(0) func identify(RecoveryDecision decision) as bool',
        close,
        'end',
        'extern "xworkRecoverySnapshotRelease" @header("xlang_xwork_recovery.h") @no_raise func _dropRecoverySnapshot(RecoverySnapshot value)',
        'export extern "xwork_recovery_snapshot*" class RecoverySnapshot @header("xlang_xwork_recovery.h") @lifetime("owned") @policy("xl6WorkRecoverySnapshotPolicy")',
        'native point handle',
        'extern "xworkRecoverySnapshotCount" @no_raise @c_const(0) get count() as c_size',
        'extern "xl6WorkRecoveryAt" @no_raise func at(c_size index, RecoveryCallInfo row) as bool',
        'extern "xl6WorkValidate" @no_raise @c_const(0) @c_const(1) func validate(ResumeOptions options, WorkError issue) as bool',
        'extern "xl6WorkRetainRecovery" @no_raise @c_result("owned_view") @factory(1,0,_dropRecoverySnapshot) func retain() as RecoverySnapshot?',
        close,
        'end',
        'extern "xl6WorkDropSubagentType" @header("xlang_xwork_subagents.h") @no_raise @nonblocking @c_result("local_drop") func _dropSubagentType(SubagentType value)',
        'export extern "xwork_subagent_type*" class SubagentType @header("xlang_xwork_subagents.h") @lifetime("owned") @policy("xl6WorkSubagentTypePolicy")',
        'native point handle',
        'static extern "xl6WorkSubagentTypeInit" @no_raise @c_result("owned_view") @factory(0,_dropSubagentType) @c_inplace("xwork_subagent_type") func open() as SubagentType',
        'extern "uMaxTurns" @c_field get maxTurns() as c_uint',
        'extern "uMaxTurns" @c_field let maxTurns(c_uint value)',
        'extern "uTimeoutMs" @c_field get timeoutMs() as c_uint',
        'extern "uTimeoutMs" @c_field let timeoutMs(c_uint value)',
        'extern "uMaxOutputTokens" @c_field get maxOutputTokens() as c_uint',
        'extern "uMaxOutputTokens" @c_field let maxOutputTokens(c_uint value)',
        'extern "iMaxFinalBytes" @c_field get maxFinalBytes() as c_size',
        'extern "iMaxFinalBytes" @c_field let maxFinalBytes(c_size value)',
        'extern "bReadOnly" @c_field get readOnly() as bool',
        'extern "bReadOnly" @c_field let readOnly(bool value)',
        'extern "iToolCount" @c_field get toolCount() as c_size',
        'extern "xl6WorkSubagentTypeTools" @no_raise @c_array_group(1,0,1,"size_t",1) @c_array_input(1,0,"const char* const*","c_string") func setTools(array<string> names, int count=-1) as bool',
        close,
        'end',
        'extern "xl6WorkDropSubagentConfig" @header("xlang_xwork_subagents.h") @no_raise @nonblocking @c_result("local_drop") func _dropSubagentDefinitionConfig(SubagentDefinitionConfig value)',
        'export extern "xwork_subagent_definition_config*" class SubagentDefinitionConfig @header("xlang_xwork_subagents.h") @lifetime("owned") @policy("xl6WorkSubagentConfigPolicy")',
        'native point handle',
        'static extern "xworkSubagentDefinitionConfigInit" @no_raise @c_result("owned_view") @factory(0,_dropSubagentDefinitionConfig) @c_inplace("xwork_subagent_definition_config") func open() as SubagentDefinitionConfig',
        'extern "uContextWindowTokens" @c_field get contextWindowTokens() as uint64',
        'extern "uContextWindowTokens" @c_field let contextWindowTokens(uint64 value)',
        'extern "uMaxInputTokens" @c_field get maxInputTokens() as uint64',
        'extern "uMaxInputTokens" @c_field let maxInputTokens(uint64 value)',
        'extern "uMaxTurns" @c_field get maxTurns() as c_uint',
        'extern "uMaxTurns" @c_field let maxTurns(c_uint value)',
        'extern "uTimeoutMs" @c_field get timeoutMs() as c_uint',
        'extern "uTimeoutMs" @c_field let timeoutMs(c_uint value)',
        'extern "uMaxOutputTokens" @c_field get maxOutputTokens() as c_uint',
        'extern "uMaxOutputTokens" @c_field let maxOutputTokens(c_uint value)',
        'extern "iMaxFinalBytes" @c_field get maxFinalBytes() as c_size',
        'extern "iMaxFinalBytes" @c_field let maxFinalBytes(c_size value)',
        'extern "uAllowedEffects" @c_field get allowedEffects() as uint64',
        'extern "uAllowedEffects" @c_field let allowedEffects(uint64 value)',
        'extern "uMaxDepth" @c_field get maxDepth() as c_uint',
        'extern "uMaxDepth" @c_field let maxDepth(c_uint value)',
        'extern "bReadOnly" @c_field get readOnly() as bool',
        'extern "bReadOnly" @c_field let readOnly(bool value)',
        'extern "bAllowBackground" @c_field get allowBackground() as bool',
        'extern "bAllowBackground" @c_field let allowBackground(bool value)',
        'extern "bAllowDelegation" @c_field get allowDelegation() as bool',
        'extern "bAllowDelegation" @c_field let allowDelegation(bool value)',
        'extern "bExplicitTools" @c_field get explicitTools() as bool',
        'extern "bExplicitTools" @c_field let explicitTools(bool value)',
        'extern "bRequireVerificationAfterWrite" @c_field get requireVerificationAfterWrite() as bool',
        'extern "bRequireVerificationAfterWrite" @c_field let requireVerificationAfterWrite(bool value)',
        'extern "iToolCount" @c_field get toolCount() as c_size',
        'extern "iSkillCount" @c_field get skillCount() as c_size',
        'extern "xl6WorkSetTools" @no_raise @c_array_group(1,0,1,"size_t",1) @c_array_input(1,0,"const char* const*","c_string") func setTools(array<string> names, int count=-1) as bool',
        'extern "xl6WorkSetSkills" @no_raise @c_array_group(1,0,1,"size_t",1) @c_array_input(1,0,"const char* const*","c_string") func setSkills(array<string> names, int count=-1) as bool',
        close,
        'end',
        'extern "xl6WorkDropSubagentList" @header("xlang_xwork_subagents.h") @no_raise @nonblocking @c_result("local_drop") func _dropSubagentDefinitions(SubagentDefinitions value)',
        'export extern "XL6WorkSubagentList*" class SubagentDefinitions @header("xlang_xwork_subagents.h") @lifetime("owned") @policy("xl6WorkSubagentListPolicy")',
        'native point handle',
        'static extern "xl6WorkInitSubagentList" @no_raise @c_result("owned_view") @factory(0,_dropSubagentDefinitions) @c_inplace("XL6WorkSubagentList") func open() as SubagentDefinitions',
        'extern "xl6WorkSubagentListCount" @no_raise @c_const(0) get count() as c_size',
        'extern "xl6WorkAddSubagent" @no_raise @c_const(1) @c_pack(2,"XL6WorkSubagentText",1,5) @c_pack_field(2,"name",1,"c_string") @c_pack_field(2,"description",2,"c_string") @c_pack_field(2,"prompt",3,"c_string") @c_pack_field(2,"model",4,"c_string") @c_pack_field(2,"effort",5,"c_string") func add(SubagentDefinitionConfig config, string name, string description, string systemPrompt, string? model=null, string? reasoningEffort=null) as bool',
        'extern "xl6WorkDropSubagentList" @no_raise func clear()',
        close,
        'end',
        'extern "xl6WorkDropSubagentInfo" @header("xlang_xwork_subagents.h") @no_raise @nonblocking @c_result("local_drop") func _dropSubagentDefinitionInfo(SubagentDefinitionInfo value)',
        'export extern "XL6WorkSubagentInfo*" class SubagentDefinitionInfo @header("xlang_xwork_subagents.h") @lifetime("owned") @policy("xl6WorkSubagentInfoPolicy")',
        'native point handle',
        'static extern "xl6WorkInitSubagentInfo" @no_raise @c_result("owned_view") @factory(0,_dropSubagentDefinitionInfo) @c_inplace("XL6WorkSubagentInfo") func open() as SubagentDefinitionInfo',
        'extern "xl6WorkSubagentCatalogGeneration" @no_raise @c_const(0) get catalogGeneration() as uint64',
        'extern "xl6WorkSubagentName" @no_raise @c_const(0) @c_result("cstring") get name() as string?',
        'extern "xl6WorkSubagentDescription" @no_raise @c_const(0) @c_result("cstring") get description() as string?',
        'extern "xl6WorkSubagentSystemPrompt" @no_raise @c_const(0) @c_result("cstring") get systemPrompt() as string?',
        'extern "xl6WorkSubagentModel" @no_raise @c_const(0) @c_result("cstring") get model() as string?',
        'extern "xl6WorkSubagentReasoningEffort" @no_raise @c_const(0) @c_result("cstring") get reasoningEffort() as string?',
        'extern "xl6WorkSubagentToolCount" @no_raise @c_const(0) get toolCount() as c_size',
        'extern "xl6WorkSubagentSkillCount" @no_raise @c_const(0) get skillCount() as c_size',
        'extern "xl6WorkSubagentContextWindowTokens" @no_raise @c_const(0) get contextWindowTokens() as uint64',
        'extern "xl6WorkSubagentMaxInputTokens" @no_raise @c_const(0) get maxInputTokens() as uint64',
        'extern "xl6WorkSubagentMaxTurns" @no_raise @c_const(0) get maxTurns() as c_uint',
        'extern "xl6WorkSubagentTimeoutMs" @no_raise @c_const(0) get timeoutMs() as c_uint',
        'extern "xl6WorkSubagentMaxOutputTokens" @no_raise @c_const(0) get maxOutputTokens() as c_uint',
        'extern "xl6WorkSubagentMaxFinalBytes" @no_raise @c_const(0) get maxFinalBytes() as c_size',
        'extern "xl6WorkSubagentAllowedEffects" @no_raise @c_const(0) get allowedEffects() as uint64',
        'extern "xl6WorkSubagentMaxDepth" @no_raise @c_const(0) get maxDepth() as c_uint',
        'extern "xl6WorkSubagentReadOnly" @no_raise @c_const(0) get readOnly() as bool',
        'extern "xl6WorkSubagentAllowBackground" @no_raise @c_const(0) get allowBackground() as bool',
        'extern "xl6WorkSubagentAllowDelegation" @no_raise @c_const(0) get allowDelegation() as bool',
        'extern "xl6WorkSubagentToolAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func toolAt(c_size index) as string?',
        'extern "xl6WorkSubagentSkillAt" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func skillAt(c_size index) as string?',
        close,
        'end',
        'export extern "XL6WorkSubagentPolicy" struct SubagentPolicy @header("xlang_xwork_subagents.h")',
        'bool ok',
        'uint64 catalogGeneration',
        'c_size toolCount',
        'c_size skillCount',
        'uint64 contextWindowTokens',
        'uint64 maxInputTokens',
        'c_uint maxTurns',
        'c_uint timeoutMs',
        'c_uint maxOutputTokens',
        'c_size maxFinalBytes',
        'uint64 allowedEffects',
        'c_uint maxDepth',
        'bool readOnly',
        'bool allowBackground',
        'bool allowDelegation',
        'end',
        'extern "xworkSubagentCatalogRelease" @header("xlang_xwork_subagents.h") @no_raise func _dropSubagentCatalog(SubagentCatalog value)',
        'export extern "xwork_subagent_catalog*" class SubagentCatalog @header("xlang_xwork_subagents.h") @lifetime("owned") @policy("xl6WorkSubagentCatalogPolicy")',
        'native point handle',
        'extern "xworkSubagentCatalogCount" @no_raise @c_const(0) get count() as c_size',
        'extern "xworkSubagentCatalogGeneration" @no_raise @c_const(0) get generation() as uint64',
        'extern "xl6WorkSubagentPolicyAt" @no_raise @c_const(0) func policyAt(c_size index) as SubagentPolicy',
        'extern "xl6WorkSubagentAt" @no_raise func definitionAt(c_size index, SubagentDefinitionInfo row) as bool',
        'extern "xl6WorkRetainSubagents" @no_raise @c_result("owned_view") @factory(1,0,_dropSubagentCatalog) func retain() as SubagentCatalog?',
        close,
        'end',
        'extern "xl6WorkDropBatchItem" @header("xlang_xwork_batch.h") @no_raise @nonblocking @c_result("local_drop") func _dropToolBatchItemInfo(ToolBatchItemInfo value)',
        'export extern "XL6WorkBatchItem*" class ToolBatchItemInfo @header("xlang_xwork_batch.h") @lifetime("owned") @policy("xl6WorkBatchItemPolicy")',
        'native point handle',
        'static extern "xl6WorkBatchItemInit" @no_raise @c_result("owned_view") @factory(0,_dropToolBatchItemInfo) @c_inplace("XL6WorkBatchItem") func open() as ToolBatchItemInfo',
        'extern "xl6WorkBatchSequence" @no_raise @c_const(0) get sequence() as c_size',
        'extern "xl6WorkBatchWave" @no_raise @c_const(0) get wave() as c_uint',
        'extern "xl6WorkBatchToolName" @no_raise @c_const(0) @c_result("cstring") get toolName() as string?',
        'extern "xl6WorkBatchEffects" @no_raise @c_const(0) get effects() as uint64',
        'extern "xl6WorkBatchParallelSafe" @no_raise @c_const(0) get parallelSafe() as bool',
        'extern "xl6WorkBatchSerialGroup" @no_raise @c_const(0) @c_result("cstring") get serialGroup() as string?',
        'extern "xl6WorkBatchInlineBytes" @no_raise @c_const(0) get inlineBytes() as c_size',
        'extern "xl6WorkBatchResourceCount" @no_raise @c_const(0) get resourceCount() as c_size',
        'extern "xl6WorkBatchResourceKind" @no_raise @c_const(0) @c_output(2,1) func resourceKindAt(c_size index) as c_uint',
        'extern "xl6WorkBatchResourceAccess" @no_raise @c_const(0) @c_output(2,1) func resourceAccessAt(c_size index) as c_uint',
        'extern "xl6WorkBatchResourceName" @no_raise @c_const(0) @c_output(2,1) @c_output_view(2,"cstring") func resourceNameAt(c_size index) as string?',
        close,
        'end',
        'extern "xworkToolBatchPlanRelease" @header("xlang_xwork_batch.h") @no_raise func _dropToolBatchPlan(ToolBatchPlan value)',
        'export extern "xwork_tool_batch_plan*" class ToolBatchPlan @header("xlang_xwork_batch.h") @lifetime("owned") @policy("xl6WorkBatchPlanPolicy")',
        'native point handle',
        'extern "xworkToolBatchPlanCount" @no_raise @c_const(0) get count() as c_size',
        'extern "xworkToolBatchPlanWaveCount" @no_raise @c_const(0) get waveCount() as c_uint',
        'extern "xl6WorkBatchItemAt" @no_raise func itemAt(c_size index, ToolBatchItemInfo row) as bool',
        'extern "xl6WorkRetainBatchPlan" @no_raise @c_result("owned_view") @factory(1,0,_dropToolBatchPlan) func retain() as ToolBatchPlan?',
        close,
        'end',
        ('extern "xl6WorkDropToolInfo" @header("xlang_xwork_catalog.h") @no_raise @nonblocking @c_result("local_drop") func'
         ' _dropToolInfo(ToolInfo value)'),
        ('export extern "XL6WorkToolInfo*" class ToolInfo @header("xlang_xwork_catalog.h") @lifetime("owned")'
         ' @policy("xl6WorkToolInfoPolicy")'),
        'native point handle',
        ('static extern "xl6WorkToolInfoInit" @no_raise @c_result("owned_view") @factory(0,_dropToolInfo)'
         ' @c_inplace("XL6WorkToolInfo") func open() as ToolInfo'),
        'extern "xl6WorkToolName" @no_raise @c_const(0) @c_result("cstring") get name() as string?',
        'extern "xl6WorkToolDescription" @no_raise @c_const(0) @c_result("cstring") get description() as string?',
        'extern "xl6WorkToolParametersJson" @no_raise @c_const(0) @c_result("cstring") get parametersJson() as string?',
        'extern "xl6WorkToolSource" @no_raise @c_const(0) @c_result("cstring") get source() as string?',
        'extern "xl6WorkToolStrict" @no_raise @c_const(0) get strict() as bool',
        'extern "xl6WorkToolEffects" @no_raise @c_const(0) get effects() as uint64',
        'extern "xl6WorkToolCatalogGeneration" @no_raise @c_const(0) get catalogGeneration() as uint64',
        'extern "xl6WorkToolDescribesPermissions" @no_raise @c_const(0) get describesPermissions() as bool',
        'extern "xl6WorkToolUsesResultWriter" @no_raise @c_const(0) get usesResultWriter() as bool',
        'extern "xl6WorkToolMaxResultBytes" @no_raise @c_const(0) get maxResultBytes() as c_size',
        'extern "xl6WorkToolParallelSafe" @no_raise @c_const(0) get parallelSafe() as bool',
        'extern "xl6WorkToolSerialGroup" @no_raise @c_const(0) @c_result("cstring") get serialGroup() as string?',
        close,
        'end',
        ('extern "xl6WorkDropToolConcurrency" @header("xlang_xwork_catalog.h") @no_raise @nonblocking'
         ' @c_result("local_drop") func _dropToolConcurrency(ToolConcurrencyConfig value)'),
        ('export extern "xwork_tool_concurrency_config*" class ToolConcurrencyConfig @header("xlang_xwork_catalog.h")'
         ' @lifetime("owned") @policy("xl6WorkToolConcurrencyPolicy")'),
        'native point handle',
        ('static extern "xworkToolConcurrencyConfigInit" @no_raise @c_result("owned_view") @factory(0,_dropToolConcurrency)'
         ' @c_inplace("xwork_tool_concurrency_config") func open() as ToolConcurrencyConfig'),
        'extern "uSize" @c_field get size() as c_uint',
        'extern "uSize" @c_field let size(c_uint value)',
        'extern "uAbiVersion" @c_field get abiVersion() as c_uint',
        'extern "uAbiVersion" @c_field let abiVersion(c_uint value)',
        'extern "bParallelSafe" @c_field get parallelSafe() as bool',
        'extern "bParallelSafe" @c_field let parallelSafe(bool value)',
        close,
        'end',
        'export extern "xwork_result_limits" struct ResultLimits @header("xlang_xwork_agent.h")',
        'c_size BatchBytes',
        'c_size MaxBytes',
        'c_size ReadBytes',
        'c_size SearchBytes',
        'c_size ProcessBytes',
        'c_size MutationBytes',
        'c_size AgentBytes',
        'c_size OtherBytes',
        'end',
        'export extern "xwork_process_limits" struct ProcessLimits @header("xlang_xwork_agent.h")',
        'c_size PreviewBytes',
        'uint64 CaptureBytes',
        'uint64 StoreBytes',
        'uint64 MaxAgeSeconds',
        'bool DisableAutoSave',
        'bool DisableFolding',
        'end',
        ('extern "xl6WorkDropDefinitionConfig" @header("xlang_xwork_agent.h") @no_raise @nonblocking @c_result("local_drop")'
         ' func _dropAgentDefinitionConfig(AgentDefinitionConfig value)'),
        ('export extern "xwork_agent_definition_config*" class AgentDefinitionConfig @header("xlang_xwork_agent.h")'
         ' @lifetime("owned") @policy("xl6WorkAgentDefinitionConfigPolicy")'),
        'native point handle',
        ('static extern "xworkAgentDefinitionConfigInit" @no_raise @c_result("owned_view")'
         ' @factory(0,_dropAgentDefinitionConfig) @c_inplace("xwork_agent_definition_config") func open() as'
         ' AgentDefinitionConfig'),
        'extern "sId" @c_field @c_result("cstring") get id() as string',
        'extern "sSystemPrompt" @c_field @c_result("cstring") get systemPrompt() as string',
        'extern "uSize" @c_field get size() as c_uint',
        'extern "uSize" @c_field let size(c_uint value)',
        'extern "uAbiVersion" @c_field get abiVersion() as c_uint',
        'extern "uAbiVersion" @c_field let abiVersion(c_uint value)',
        'extern "eApprovalMode" @c_field get approvalMode() as c_uint',
        'extern "eApprovalMode" @c_field let approvalMode(c_uint value)',
        'extern "eEolPolicy" @c_field get eolPolicy() as c_uint',
        'extern "eEolPolicy" @c_field let eolPolicy(c_uint value)',
        'extern "uCommandTimeoutMs" @c_field get commandTimeoutMs() as c_uint',
        'extern "uCommandTimeoutMs" @c_field let commandTimeoutMs(c_uint value)',
        'extern "uMaxAgentTurns" @c_field get maxAgentTurns() as c_uint',
        'extern "uMaxAgentTurns" @c_field let maxAgentTurns(c_uint value)',
        'extern "uRepeatedToolBatchLimit" @c_field get repeatedToolBatchLimit() as c_uint',
        'extern "uRepeatedToolBatchLimit" @c_field let repeatedToolBatchLimit(c_uint value)',
        'extern "uConsecutiveFailureLimit" @c_field get consecutiveFailureLimit() as c_uint',
        'extern "uConsecutiveFailureLimit" @c_field let consecutiveFailureLimit(c_uint value)',
        'extern "uMaxManagedTasks" @c_field get maxManagedTasks() as c_uint',
        'extern "uMaxManagedTasks" @c_field let maxManagedTasks(c_uint value)',
        'extern "uCompletionVerificationRetries" @c_field get completionVerificationRetries() as c_uint',
        'extern "uCompletionVerificationRetries" @c_field let completionVerificationRetries(c_uint value)',
        'extern "uCompactionQualityRetries" @c_field get compactionQualityRetries() as c_uint',
        'extern "uCompactionQualityRetries" @c_field let compactionQualityRetries(c_uint value)',
        'extern "uModelRetries" @c_field get modelRetries() as c_uint',
        'extern "uModelRetries" @c_field let modelRetries(c_uint value)',
        'extern "bAsyncCompaction" @c_field get asyncCompaction() as bool',
        'extern "bAsyncCompaction" @c_field let asyncCompaction(bool value)',
        'extern "ResultLimits" @c_field get resultLimits() as ResultLimits',
        'extern "ProcessLimits" @c_field get processLimits() as ProcessLimits',
        'extern "xl6WorkSetDefinitionResults" @no_raise @c_ref(0) func setResultLimits(ResultLimits limits)',
        'extern "xl6WorkSetDefinitionLimits" @no_raise @c_ref(0) func setProcessLimits(ProcessLimits limits)',
        'extern "iMaxCapturedCommandBytes" @c_field get maxCapturedCommandBytes() as c_size',
        'extern "iMaxCapturedCommandBytes" @c_field let maxCapturedCommandBytes(c_size value)',
        'extern "bRegisterBuiltinTools" @c_field get registerBuiltinTools() as bool',
        'extern "bRegisterBuiltinTools" @c_field let registerBuiltinTools(bool value)',
        'extern "bAutoSaveSession" @c_field get autoSaveSession() as bool',
        'extern "bAutoSaveSession" @c_field let autoSaveSession(bool value)',
        'extern "bAllowArtifactWrites" @c_field get allowArtifactWrites() as bool',
        'extern "bAllowArtifactWrites" @c_field let allowArtifactWrites(bool value)',
        'extern "bRequireVerificationAfterWrite" @c_field get requireVerificationAfterWrite() as bool',
        'extern "bRequireVerificationAfterWrite" @c_field let requireVerificationAfterWrite(bool value)',
        'extern "bInjectSystemPrompt" @c_field get injectSystemPrompt() as bool',
        'extern "bInjectSystemPrompt" @c_field let injectSystemPrompt(bool value)',
        'extern "uMaxParallelTools" @c_field get maxParallelTools() as c_uint',
        'extern "uMaxParallelTools" @c_field let maxParallelTools(c_uint value)',
        'extern "uMaxSubagentDepth" @c_field get maxSubagentDepth() as c_uint',
        'extern "uMaxSubagentDepth" @c_field let maxSubagentDepth(c_uint value)',
        'extern "uMaxConcurrentSubagents" @c_field get maxConcurrentSubagents() as c_uint',
        'extern "uMaxConcurrentSubagents" @c_field let maxConcurrentSubagents(c_uint value)',
        close,
        'end',
        ('extern "xworkAgentDefinitionRelease" @header("xlang_xwork_agent.h") @no_raise func'
         ' _dropAgentDefinition(AgentDefinition value)'),
        ('export extern "xwork_agent_definition*" class AgentDefinition @header("xlang_xwork_agent.h") @lifetime("owned")'
         ' @policy("xl6WorkAgentDefinitionPolicy")'),
        'native point handle',
        ('static extern "xl6WorkDefinition" @no_raise @c_pack(2,"XL6WorkDefinitionText",2,4)'
         ' @c_pack_field(2,"id",2,"c_string") @c_pack_field(2,"prompt",3,"c_string") @c_pack_field(2,"model",4,"c_string")'
         ' @c_pack_field(2,"effort",5,"c_string") @c_result("owned_view") @factory(3,0,_dropAgentDefinition) func'
         ' open(AgentDefinitionConfig config, WorkError issue, string? id=null, string? systemPrompt=null, string?'
         ' model=null, string? reasoningEffort=null) as AgentDefinition?'),
        ('extern "xl6WorkRetainDefinition" @no_raise @c_result("owned_view") @factory(1,0,_dropAgentDefinition) func'
         ' retain() as AgentDefinition?'),
        close,
        'end',
        ('extern "xl6WorkDropAgentOptions" @header("xlang_xwork_agent.h") @no_raise @nonblocking @c_result("local_drop")'
         ' func _dropAgentOptions(AgentOptions value)'),
        ('export extern "xwork_agent_options*" class AgentOptions @header("xlang_xwork_agent.h") @lifetime("owned")'
         ' @policy("xl6WorkAgentOptionsPolicy")'),
        'native point handle',
        ('static extern "xworkAgentOptionsInit" @no_raise @c_result("owned_view") @factory(0,_dropAgentOptions)'
         ' @c_inplace("xwork_agent_options") func open() as AgentOptions'),
        'extern "uSize" @c_field get size() as c_uint',
        'extern "uSize" @c_field let size(c_uint value)',
        'extern "uAbiVersion" @c_field get abiVersion() as c_uint',
        'extern "uAbiVersion" @c_field let abiVersion(c_uint value)',
        'extern "uDeadline" @c_field get deadline() as uint64',
        'extern "uDeadline" @c_field let deadline(uint64 value)',
        close,
        'end',
        ('extern "xl6WorkDropAgentConfig" @header("xlang_xwork_agent.h") @no_raise @nonblocking @c_result("local_drop") func'
         ' _dropAgentConfig(AgentConfig value)'),
        ('export extern "xwork_agent_config*" class AgentConfig @header("xlang_xwork_agent.h") @lifetime("owned")'
         ' @policy("xl6WorkAgentConfigPolicy")'),
        'native point handle',
        ('static extern "xworkAgentConfigInit" @no_raise @c_result("owned_view") @factory(0,_dropAgentConfig)'
         ' @c_inplace("xwork_agent_config") func open() as AgentConfig'),
        'extern "uDeadline" @c_field get deadline() as uint64',
        'extern "uDeadline" @c_field let deadline(uint64 value)',
        'extern "eApprovalMode" @c_field get approvalMode() as c_uint',
        'extern "eApprovalMode" @c_field let approvalMode(c_uint value)',
        'extern "eEolPolicy" @c_field get eolPolicy() as c_uint',
        'extern "eEolPolicy" @c_field let eolPolicy(c_uint value)',
        'extern "uCommandTimeoutMs" @c_field get commandTimeoutMs() as c_uint',
        'extern "uCommandTimeoutMs" @c_field let commandTimeoutMs(c_uint value)',
        'extern "uMaxAgentTurns" @c_field get maxAgentTurns() as c_uint',
        'extern "uMaxAgentTurns" @c_field let maxAgentTurns(c_uint value)',
        'extern "uRepeatedToolBatchLimit" @c_field get repeatedToolBatchLimit() as c_uint',
        'extern "uRepeatedToolBatchLimit" @c_field let repeatedToolBatchLimit(c_uint value)',
        'extern "uConsecutiveFailureLimit" @c_field get consecutiveFailureLimit() as c_uint',
        'extern "uConsecutiveFailureLimit" @c_field let consecutiveFailureLimit(c_uint value)',
        'extern "uMaxManagedProcesses" @c_field get maxManagedProcesses() as c_uint',
        'extern "uMaxManagedProcesses" @c_field let maxManagedProcesses(c_uint value)',
        'extern "uCompletionVerificationRetries" @c_field get completionVerificationRetries() as c_uint',
        'extern "uCompletionVerificationRetries" @c_field let completionVerificationRetries(c_uint value)',
        'extern "uCompactionQualityRetries" @c_field get compactionQualityRetries() as c_uint',
        'extern "uCompactionQualityRetries" @c_field let compactionQualityRetries(c_uint value)',
        'extern "uModelRetries" @c_field get modelRetries() as c_uint',
        'extern "uModelRetries" @c_field let modelRetries(c_uint value)',
        'extern "bAsyncCompaction" @c_field get asyncCompaction() as bool',
        'extern "bAsyncCompaction" @c_field let asyncCompaction(bool value)',
        'extern "ResultLimits" @c_field get resultLimits() as ResultLimits',
        'extern "ProcessLimits" @c_field get processLimits() as ProcessLimits',
        'extern "xl6WorkSetAgentResults" @no_raise @c_ref(0) func setResultLimits(ResultLimits limits)',
        'extern "xl6WorkSetAgentLimits" @no_raise @c_ref(0) func setProcessLimits(ProcessLimits limits)',
        'extern "iMaxCapturedCommandBytes" @c_field get maxCapturedCommandBytes() as c_size',
        'extern "iMaxCapturedCommandBytes" @c_field let maxCapturedCommandBytes(c_size value)',
        'extern "bRegisterBuiltinTools" @c_field get registerBuiltinTools() as bool',
        'extern "bRegisterBuiltinTools" @c_field let registerBuiltinTools(bool value)',
        'extern "bAutoSaveSession" @c_field get autoSaveSession() as bool',
        'extern "bAutoSaveSession" @c_field let autoSaveSession(bool value)',
        'extern "bAllowArtifactWrites" @c_field get allowArtifactWrites() as bool',
        'extern "bAllowArtifactWrites" @c_field let allowArtifactWrites(bool value)',
        'extern "bRequireVerificationAfterWrite" @c_field get requireVerificationAfterWrite() as bool',
        'extern "bRequireVerificationAfterWrite" @c_field let requireVerificationAfterWrite(bool value)',
        'extern "bInjectSystemPrompt" @c_field get injectSystemPrompt() as bool',
        'extern "bInjectSystemPrompt" @c_field let injectSystemPrompt(bool value)',
        'extern "uMaxParallelTools" @c_field get maxParallelTools() as c_uint',
        'extern "uMaxParallelTools" @c_field let maxParallelTools(c_uint value)',
        'extern "uMaxSubagentDepth" @c_field get maxSubagentDepth() as c_uint',
        'extern "uMaxSubagentDepth" @c_field let maxSubagentDepth(c_uint value)',
        'extern "uMaxConcurrentSubagents" @c_field get maxConcurrentSubagents() as c_uint',
        'extern "uMaxConcurrentSubagents" @c_field let maxConcurrentSubagents(c_uint value)',
        close,
        'end',
        'extern "xl6WorkDropAgent" @header("xlang_xwork_agent.h") @no_raise func _dropAgent(Agent value)',
        ('export extern "XL6WorkAgent*" class Agent @header("xlang_xwork_catalog.h") @lifetime("owned")'
         ' @policy("xl6WorkAgentPolicy") @scope("XL6WorkAgentScope")'),
        'native point handle',
        ('static extern "xl6WorkAgentCreate" @no_raise @c_const(0) @c_control(1) @c_null(6,"xvalue*")'
         ' @c_pack(3,"XL6WorkAgentText",3,6) @c_pack_field(3,"workspace",3,"c_string")'
         ' @c_pack_field(3,"prompt",4,"c_string") @c_pack_field(3,"sessionPath",5,"c_string")'
         ' @c_pack_field(3,"artifacts",6,"c_string") @c_pack_field(3,"model",7,"c_string")'
         ' @c_pack_field(3,"effort",8,"c_string") @c_result("owned_view") @factory(7,0,_dropAgent) func open(AgentConfig'
         ' config, sessions.Session session, WorkError issue, string workspace, string? systemPrompt=null, string?'
         ' sessionPath=null, string? artifactDirectory=null, string? model=null, string? reasoningEffort=null, xllm.Client?'
         ' modelClient=null, ArtifactStore? store=null) as Agent?'),
        ('static extern "xl6WorkAgentCreateWithToken" @no_raise @c_const(0) @c_control(1) @c_pack(4,"XL6WorkAgentText",4,6)'
         ' @c_pack_field(4,"workspace",4,"c_string") @c_pack_field(4,"prompt",5,"c_string")'
         ' @c_pack_field(4,"sessionPath",6,"c_string") @c_pack_field(4,"artifacts",7,"c_string")'
         ' @c_pack_field(4,"model",8,"c_string") @c_pack_field(4,"effort",9,"c_string") @c_result("owned_view")'
         ' @factory(7,0,_dropAgent) func open(AgentConfig config, sessions.Session session, WorkError issue,'
         ' CancellationToken token, string workspace, string? systemPrompt=null, string? sessionPath=null, string?'
         ' artifactDirectory=null, string? model=null, string? reasoningEffort=null, xllm.Client? modelClient=null,'
         ' ArtifactStore? store=null) as Agent?'),
        ('static extern "xl6WorkAgentOpen" @no_raise @c_const(2) @c_control(3) @c_null(8,"xvalue*")'
         ' @c_pack(5,"XL6WorkAgentPaths",5,3) @c_pack_field(5,"workspace",5,"c_string")'
         ' @c_pack_field(5,"sessionPath",6,"c_string") @c_pack_field(5,"artifacts",7,"c_string") @c_result("owned_view")'
         ' @factory(9,0,_dropAgent) func openWithRuntime(Runtime runtime, AgentDefinition definition, AgentOptions options,'
         ' sessions.Session session, WorkError issue, string workspace, string? sessionPath=null, string?'
         ' artifactDirectory=null, xllm.Client? modelClient=null, ArtifactStore? store=null) as Agent?'),
        ('static extern "xl6WorkAgentOpenWithToken" @no_raise @c_const(2) @c_control(3) @c_pack(6,"XL6WorkAgentPaths",6,3)'
         ' @c_pack_field(6,"workspace",6,"c_string") @c_pack_field(6,"sessionPath",7,"c_string")'
         ' @c_pack_field(6,"artifacts",8,"c_string") @c_result("owned_view") @factory(9,0,_dropAgent) func'
         ' openWithRuntime(Runtime runtime, AgentDefinition definition, AgentOptions options, sessions.Session session,'
         ' WorkError issue, CancellationToken token, string workspace, string? sessionPath=null, string?'
         ' artifactDirectory=null, xllm.Client? modelClient=null, ArtifactStore? store=null) as Agent?'),
        'extern "xl6WorkAgentWorkspace" @no_raise @c_const(0) @c_result("cstring") get workspaceRoot() as string',
        'extern "xl6WorkAgentToolCount" @no_raise @c_const(0) get toolCount() as c_size',
        'extern "xl6WorkAgentSetFileScope" @no_raise func setFileScope(FileScope scope, WorkError issue) as bool',
        'extern "xl6WorkAgentAllowExternalPaths" @no_raise func allowExternalPaths(bool allow, WorkError issue) as bool',
        ('extern "xl6WorkAgentMountDirectory" @no_raise @c_cstr(0) @c_cstr(1) func mountDirectory(string alias, string'
         ' directory, WorkError issue) as bool'),
        'extern "xl6WorkWatchdog" @no_raise func taskWatchdog() as WatchdogDigest',
        'extern "xl6WorkAgentGeneration" @no_raise @c_const(0) get toolRegistryGeneration() as uint64',
        ('extern "xl6WorkAgentCatalog" @no_raise @c_result("owned_view") @factory(1,0,_dropToolCatalog) func'
         ' toolCatalogSnapshot() as ToolCatalog?'),
        'extern "xl6WorkAgentToolAt" @no_raise func toolAt(c_size index, ToolInfo row) as bool',
        'extern "xl6WorkAgentAdoptRuntimeToolCatalog" @no_raise func adoptRuntimeToolCatalog(WorkError issue) as bool',
        ('extern "xl6WorkAgentRegisterBuiltinReadOnlyTools" @no_raise func registerBuiltinReadOnlyTools(WorkError issue) as'
         ' bool'),
        'extern "xl6WorkAgentRegisterBuiltinTools" @no_raise func registerBuiltinTools(WorkError issue) as bool',
        'extern "xl6WorkSetProcessOwner" @no_raise func setProcessOwner(ProcessOwner? owner, WorkError issue) as bool',
        'extern "xl6WorkRegisterAgent" @header("xlang_xwork_tools.h") @no_raise @c_pack(3,"XL6WorkToolText",2,5) @c_pack_field(3,"name",2,"c_string") @c_pack_field(3,"description",3,"c_string") @c_pack_field(3,"parameters",4,"c_string") @c_pack_field(3,"source",5,"c_string") @c_pack_field(3,"serialGroup",6,"c_string") func registerTool(ToolHandler handler, WorkError issue, string name, string description, string parametersJson, string? source=null, string? serialGroup=null) as bool',
        'extern "xl6WorkReplaceAgent" @header("xlang_xwork_tools.h") @no_raise @c_cstr(0) func replaceToolsBySource(string source, ToolDefinitions definitions, WorkError issue) as ToolRemoval',
        'extern "xl6WorkAgentUnregisterTool" @no_raise @c_cstr(0) func unregisterTool(string name, WorkError issue) as bool',
        ('extern "xl6WorkUnregisterSource" @no_raise @c_cstr(0) func unregisterToolsBySource(string source, WorkError issue)'
         ' as ToolRemoval'),
        ('extern "xl6WorkAgentConcurrencyDefault" @no_raise @c_cstr(2) @c_null(4,"const char*") func'
         ' configureToolConcurrency(ToolConcurrencyConfig config, WorkError issue, string name) as bool'),
        ('extern "xl6WorkAgentConcurrency" @no_raise @c_cstr(2) @c_cstr(3) func'
         ' configureToolConcurrency(ToolConcurrencyConfig config, WorkError issue, string name, string serialGroup) as bool'),
        'extern "xl6WorkAgentSetMcpServers" @no_raise @c_array_group(1,0,1,"size_t",1) @c_array_input(1,0,"const char* const*","c_string") func setMcpServers(array<string> ids, int count, WorkError issue) as bool',
        'extern "xl6WorkAgentRegisterMcpDiscoveryTools" @no_raise func registerMcpDiscoveryTools(WorkError issue) as bool',
        'extern "xl6WorkAgentMcpSelection" @no_raise @c_cstr(0) func mcpSelection(string wire, McpSelection row) as bool',
        'extern "xl6WorkAgentFindMcpSelection" @no_raise @c_cstr(0) @c_cstr(1) func findMcpSelection(string server, string remote, McpSelection row) as bool',
        'extern "xl6WorkRestoreMcpDefault" @no_raise @c_const(1) @c_null(5,"xvalue*") func restoreMcpTool(McpSelection row, uint64 allowedEffects, c_size maxSchemaBytes, uint64 deadline, WorkError issue) as bool',
        'extern "xl6WorkRestoreMcp" @no_raise @c_const(1) func restoreMcpTool(McpSelection row, uint64 allowedEffects, c_size maxSchemaBytes, uint64 deadline, CancellationToken token, WorkError issue) as bool',
        'extern "xl6WorkAgentLoadMcpTool" @no_raise @c_cstr(0) @c_cstr(1) func loadMcpTool(string serverId, string toolName, WorkError issue) as bool',
        'extern "xl6WorkTakeTaskNotices" @no_raise func takeTaskNotices(TaskNotices output, c_size capacity) as bool',
        'extern "xl6WorkRun" @no_raise @c_cstr(0) func run(string prompt, RunResult result, WorkError issue) as c_int',
        'extern "xl6WorkResume" @no_raise func resume(RunResult result, WorkError issue) as c_int',
        'extern "xl6WorkFinishInterrupted" @no_raise func finishInterrupted(uint64 expectedSequence, WorkError issue) as uint64',
        'extern "xl6WorkResumeWithOptions" @no_raise func resumeWithOptions(ResumeOptions options, RunResult result, WorkError issue) as c_int',
        'extern "xl6WorkResumeOne" @no_raise @c_const(1) @c_cstr(1) func resumeWithOptions(RecoveryDecision decision, string toolCallId, RunResult result, WorkError issue) as c_int',
        'extern "xl6WorkCompact" @no_raise func compact(WorkError issue) as c_int',
        'extern "xl6WorkWaitRecovery" @no_raise @c_cstr(0) func waitRecovery(string stage, WorkError issue, c_uint attempt) as bool',
        'extern "xl6WorkRunReadOnlySubagent" @no_raise @c_const(1) @c_cstr(1) @c_null(5,"const char*") func runReadOnlySubagent(ReadOnlySubagentConfig config, string task, RunResult result, WorkError issue) as c_int',
        'extern "xl6WorkRunReadOnlySubagent" @no_raise @c_const(1) @c_cstr(1) @c_cstr(4) func runReadOnlySubagent(ReadOnlySubagentConfig config, string task, RunResult result, WorkError issue, string systemPrompt) as c_int',
        'extern "xl6WorkRecoverySnapshot" @no_raise @c_result("owned_view") @factory(2,0,_dropRecoverySnapshot) func recoverySnapshot(WorkError issue) as RecoverySnapshot?',
        'extern "xl6WorkSubagentSnapshot" @no_raise @c_result("owned_view") @factory(1,0,_dropSubagentCatalog) func subagentCatalogSnapshot() as SubagentCatalog?',
        'extern "xl6WorkAgentSubagentPolicyAt" @no_raise func subagentPolicyAt(c_size index) as SubagentPolicy',
        'extern "xl6WorkAgentSubagentAt" @no_raise func subagentDefinitionAt(c_size index, SubagentDefinitionInfo row) as bool',
        'extern "xl6WorkReplaceDefault" @no_raise @c_pack(2,"XL6WorkSubagentText",1,5) @c_pack_field(2,"name",1,"c_string") @c_pack_field(2,"description",2,"c_string") @c_pack_field(2,"prompt",3,"c_string") @c_pack_field(2,"model",4,"c_string") @c_pack_field(2,"effort",5,"c_string") func replaceSubagentDefinitions(WorkError issue, string name, string description, string systemPrompt, string? model=null, string? reasoningEffort=null) as bool',
        'extern "xl6WorkReplaceOne" @no_raise @c_const(1) @c_pack(3,"XL6WorkSubagentText",2,5) @c_pack_field(3,"name",2,"c_string") @c_pack_field(3,"description",3,"c_string") @c_pack_field(3,"prompt",4,"c_string") @c_pack_field(3,"model",5,"c_string") @c_pack_field(3,"effort",6,"c_string") func replaceSubagentDefinitions(SubagentDefinitionConfig config, WorkError issue, string name, string description, string systemPrompt, string? model=null, string? reasoningEffort=null) as bool',
        'extern "xl6WorkReplaceList" @no_raise @c_const(1) func replaceSubagentDefinitions(SubagentDefinitions definitions, WorkError issue) as bool',
        'extern "xl6WorkRegisterSubagent" @no_raise @c_const(1) @c_pack(3,"XL6WorkSubagentText",2,4) @c_pack_field(3,"name",2,"c_string") @c_pack_field(3,"description",3,"c_string") @c_pack_field(3,"prompt",4,"c_string") @c_pack_field(3,"model",5,"c_string") func registerSubagentType(SubagentType config, WorkError issue, string name, string description, string systemPrompt, string? model=null) as bool',
        'extern "xl6WorkUnregisterSubagent" @no_raise @c_cstr(0) func unregisterSubagentType(string name, WorkError issue) as bool',
        'extern "xl6WorkSubagentTypeCount" @no_raise @c_const(0) get subagentTypeCount() as c_size',
        'extern "xl6WorkPlanMessage" @no_raise @c_const(1) @c_result("owned_view") @factory(5,0,_dropToolBatchPlan) func planToolBatch(xllm.Message message, WorkError issue, uint64 turn=0, uint64 deadline=0) as ToolBatchPlan?',
        'extern "xl6WorkPlanResponse" @no_raise @c_const(1) @c_result("owned_view") @factory(5,0,_dropToolBatchPlan) func planToolBatch(xllm.Response response, WorkError issue, uint64 turn=0, uint64 deadline=0) as ToolBatchPlan?',
        'extern "xl6WorkAgentRunBegin" @no_raise func runBegin(WorkError issue) as bool',
        'extern "xl6WorkAgentRunEnd" @no_raise func runEnd()',
        'extern "xl6WorkAgentCancel" @no_raise func cancel() as bool',
        close,
        'end',
    ]

    # Live callbacks and retained snapshots expose exactly the same data.
    first = next(i for i, spec in enumerate(methods) if "class RuntimeEvent " in spec)
    last = methods.index("end", first)
    agent = next(i for i, spec in enumerate(methods) if "class Agent " in spec)
    methods[agent:agent] = [
        'export extern "const XL6WorkEvent*" class AgentEvent @header("xlang_xwork_data.h") @lifetime("callback")',
        'native point handle',
        *(spec.replace(" @c_const(0)", "") for spec in methods[first + 3:last - 1]),
        'end',
        'export typedef AgentObserver = func(AgentEvent) as bool',
        'export extern "const XL6WorkApproval*" class ApprovalRequest @header("xlang_xwork_agent.h") @lifetime("callback")',
        'native point handle',
        'extern "tool" @c_field @c_result("cstring") get toolName() as string',
        'extern "effects" @c_field get effects() as uint64',
        'extern "arguments" @c_field @c_result("cstring") get argumentsJson() as string',
        'end',
        'export extern "const xwork_permission_request*" class PermissionRequest @header("xlang_xwork_agent.h") @lifetime("callback")',
        'native point handle',
        'extern "uRequestId" @c_field get requestId() as uint64',
        'extern "uAgentId" @c_field get agentId() as uint64',
        'extern "uRunId" @c_field get runId() as uint64',
        'extern "uCatalogGeneration" @c_field get catalogGeneration() as uint64',
        'extern "sToolName" @c_field @c_result("cstring") get toolName() as string',
        'extern "sToolCallId" @c_field @c_result("cstring") get toolCallId() as string?',
        'extern "uEffects" @c_field get effects() as uint64',
        'extern "eRisk" @c_field get risk() as c_uint',
        'extern "iResourceCount" @c_field get resourceCount() as c_size',
        'extern "xl6WorkResourceName" @no_raise @c_result("cstring") func resourceAt(c_size index) as string?',
        'extern "xl6WorkResourceKind" @no_raise func kindAt(c_size index) as c_uint',
        'extern "xl6WorkResourceAccess" @no_raise func accessAt(c_size index) as c_uint',
        'extern "sArgumentsJson" @c_field @c_result("cstring") get argumentsJson() as string',
        'extern "sWorkspaceRoot" @c_field @c_result("cstring") get workspaceRoot() as string?',
        'extern "uAgentTurn" @c_field get agentTurn() as uint64',
        'extern "uDeadline" @c_field get deadline() as uint64',
        'extern "xl6WorkPermissionCancelled" @no_raise get cancelled() as bool',
        'end',
        'export extern "const xwork_hook_event*" class ToolHookEvent @header("xlang_xwork_agent.h") @lifetime("callback")',
        'native point handle',
        'extern "ePhase" @c_field get phase() as c_uint',
        'extern "uAgentTurn" @c_field get agentTurn() as uint64',
        'extern "sToolName" @c_field @c_result("cstring") get toolName() as string',
        'extern "uEffects" @c_field get effects() as uint64',
        'extern "sArgumentsJson" @c_field @c_result("cstring") get argumentsJson() as string',
        'extern "sOutput" @c_field @c_result("cstring") get output() as string?',
        'extern "bSuccess" @c_field get success() as bool',
        'end',
        'export extern "const xwork_model_attempt*" class ModelAttempt @header("xlang_xwork_agent.h") @lifetime("callback")',
        'native point handle',
        'extern "ePurpose" @c_field get purpose() as c_uint',
        'extern "eKind" @c_field get kind() as c_uint',
        'extern "uAgentId" @c_field get agentId() as uint64',
        'extern "sModel" @c_field @c_result("cstring") get model() as string?',
        'extern "sReasoningEffort" @c_field @c_result("cstring") get reasoningEffort() as string?',
        'extern "uMaxOutputTokens" @c_field get maxOutputTokens() as c_uint',
        'extern "uEstimatedInputTokens" @c_field get estimatedInputTokens() as uint64',
        'extern "uDeadline" @c_field get deadline() as uint64',
        'extern "xl6WorkAttemptCancelled" @no_raise get cancelled() as bool',
        'end',
        'export extern "xwork_model_route*" class ModelRoute @header("xlang_xwork_agent.h") @lifetime("callback")',
        'native point handle',
        'extern "uOutputLimit" @c_field get outputLimit() as c_uint',
        'extern "uOutputLimit" @c_field let outputLimit(c_uint value)',
        'extern "iMaxRequestBodyBytes" @c_field get maxRequestBodyBytes() as c_size',
        'extern "iMaxRequestBodyBytes" @c_field let maxRequestBodyBytes(c_size value)',
        'extern "bRequireStrictTools" @c_field get requireStrictTools() as bool',
        'extern "bRequireStrictTools" @c_field let requireStrictTools(bool value)',
        'extern "bDisableParallel" @c_field get disableParallel() as bool',
        'extern "bDisableParallel" @c_field let disableParallel(bool value)',
        'extern "bDisableTools" @c_field get disableTools() as bool',
        'extern "bDisableTools" @c_field let disableTools(bool value)',
        'extern "xl6WorkEnableReconnect" @no_raise @c_text_view(0) @c_text_view(1) func enableReconnect(string key, string identity) as bool',
        'extern "xl6WorkEnableDraftRecovery" @no_raise func enableDraftRecovery(c_uint streamRetryLimit, bool correctArguments) as bool',
        'extern "xl6WorkEnableStepRecovery" @no_raise func enableStepRecovery(c_uint streamRetryLimit, bool correctArguments) as bool',
        'extern "xl6WorkAllowHeaderEofRecovery" @no_raise func allowHeaderEofRecovery() as bool',
        'end',
        'export typedef AcquireModel = func(ModelAttempt, ModelRoute) as bool',
        'export extern "xwork_agent_extension_context*" class AgentContext @header("xlang_xwork_agent.h") @lifetime("callback")',
        'native point handle',
        'extern "ePhase" @c_field get phase() as c_uint',
        'extern "sDefinitionId" @c_field @c_result("cstring") get definitionId() as string?',
        'extern "uDeadline" @c_field get deadline() as uint64',
        'extern "xl6WorkExtensionCancelled" @no_raise get cancelled() as bool',
        'extern "bResume" @c_field get resume() as bool',
        'extern "eRunResult" @c_field get runResult() as c_int',
        'extern "xl6WorkFinishedCode" @no_raise get runErrorCode() as c_uint',
        'extern "xl6WorkFinishedMessage" @no_raise @c_result("cstring") get runErrorMessage() as string?',
        'extern "pToolEvent" @c_field @c_result("scope_view",0) get tool() as ToolHookEvent?',
        'extern "sRecoveryStage" @c_field @c_result("cstring") get recoveryStage() as string?',
        'extern "uRecoveryAttempt" @c_field get recoveryAttempt() as c_uint',
        'extern "bRecoverySafe" @c_field get recoverySafe() as bool',
        'extern "bRecoveryProbe" @c_field get recoveryProbe() as bool',
        'extern "xl6WorkRecoveryCode" @no_raise get recoveryCode() as c_uint',
        'extern "xl6WorkRecoveryMessage" @no_raise @c_result("cstring") get recoveryMessage() as string?',
        'extern "xl6WorkRetryAfter" @no_raise func retryAfter(c_uint delayMs) as bool',
        'end',
        'export typedef AgentExtension = func(AgentContext) as c_int',
        'export typedef CheckPermission = func(PermissionRequest) as c_int',
        'export typedef ApproveTool = func(ApprovalRequest) as bool',
        'export typedef ToolHook = func(ToolHookEvent) as c_int',
        'extern "xl6WorkDropCallbacks" @header("xlang_xwork_agent.h") @no_raise func _dropCallbacks(AgentCallbacks value)',
        'export extern "XL6WorkObserver*" class AgentCallbacks @header("xlang_xwork_agent.h") @lifetime("owned") @policy("xl6WorkCallbacksPolicy")',
        'native point handle',
        'static extern "xl6WorkNewCallbacks" @no_raise @c_pack(0,"XL6WorkAgentCallbacks",0,6) @c_pack_callback_group(0,"user",1,"optional") @c_pack_field(0,"observe",0,"owned_callback") @c_pack_field(0,"permission",1,"owned_callback") @c_pack_field(0,"approval",2,"owned_callback") @c_pack_field(0,"hook",3,"owned_callback") @c_pack_field(0,"model",4,"owned_callback") @c_pack_field(0,"extension",5,"owned_callback") @c_owned_callback(0,-1,"XL6SessionCallbackOwner",0) @c_owned_callback(1,-1,"XL6SessionCallbackOwner",-1) @c_owned_callback(2,-1,"XL6SessionCallbackOwner",0) @c_owned_callback(3,-1,"XL6SessionCallbackOwner",-1) @c_owned_callback(4,-1,"XL6SessionCallbackOwner",0) @c_owned_callback(5,-1,"XL6SessionCallbackOwner",-1) @c_result("owned_view") @factory(2,0,_dropCallbacks) func open(AgentObserver? observe=null, CheckPermission? permission=null, ApproveTool? approval=null, ToolHook? hook=null, AcquireModel? model=null, AgentExtension? extension=null) as AgentCallbacks',
        'extern "xl6ForeignViewCloseV1" @no_raise @c_control(0) @c_result("bool_status") func close()',
        'end',
    ]
    for bound, native in [(False, "xl6WorkAgentCreate"), (True, "xl6WorkAgentOpen")]:
        start = next(i for i, spec in enumerate(methods) if spec.startswith(f'static extern "{native}" '))
        methods[start + 1:start + 1] = [observed_factory(bound, token, reuse)
                                        for reuse in (False, True) for token in (False, True)]
    return methods


def provider_contract(vendor, adapter, unit):
    if (vendor.count("xwork_task_event arrEvents[16];") != 1
            or adapter.count("xwork_task_event items[16];") != 1):
        raise ValueError("review task history ring and output capacity together")
    # The TinyCC compatibility definitions must cover every compiler-specific branch.
    if (vendor.count("__GNUC__") != 6 or vendor.count("__clang__") != 6
            or vendor.count("#elif defined(__GNUC__) || defined(__clang__)") != 6):
        raise ValueError("review source provider atomic branches")
    names = re.findall(r"\b(__atomic_\w+)\(", vendor)
    if names != ["__atomic_add_fetch", "__atomic_load_n", "__atomic_store_n", "__atomic_add_fetch",
                 "__atomic_sub_fetch", "__atomic_compare_exchange_n"]:
        raise ValueError("review source provider atomics")
    prefix, suffix = unit.split('#include "../vendor/xwork.h"')
    probes = re.findall(r"xrtPathStat\(([^)]+)\)", vendor)
    if (probes != ["sAbs, false, &Info", "sProbe, false, &Info", "sJournal, true, &tInfo",
                   "sResolved, false, &tInfo", "sResolved, false, &tInfo",
                   "sResolved, false, &tRootInfo", "Resolved, true, &Info",
                   "Path,true,&D->Before", "Path,true,&Now"]
            or vendor.count("MustExist || xrtErrorKind(xrtGetError())!=XERR_NOT_FOUND") != 1
            or prefix.count('#define xrtErrorKind(error) xl6WorkProbeKind(error, __func__)') != 1
            or prefix.count('#pragma push_macro("xrtErrorKind")') != 1
            or prefix.count("#undef xrtErrorKind") != 1
            or suffix.count("#undef xrtErrorKind") != 1
            or suffix.count('#pragma pop_macro("xrtErrorKind")') != 1
            or prefix.count("#define xrtPathStat(path, follow, info) xl6WorkProbe(path, follow, info, __func__)") != 1
            or prefix.count('#undef xrtPathStat') != 1
            or prefix.count('#pragma push_macro("xrtPathStat")') != 1
            or suffix.count('#pragma pop_macro("xrtPathStat")') != 1
            or suffix.count("#undef xrtPathStat") != 1):
        raise ValueError("review XWORK optional paths and handling of absent resources")
    if (vendor.count("xrtValueCount(Required)") != 2
            or vendor.count("xrtValueCount(") != 33
            or prefix.count("#define xrtValueCount(items) xl6WorkOptionalCount(items)") != 1
            or prefix.count('#pragma push_macro("xrtValueCount")') != 1
            or suffix.count('#pragma pop_macro("xrtValueCount")') != 1
            or suffix.count("#undef xrtValueCount") != 1):
        raise ValueError("review XWORK optional JSON counts and remove the workaround when upstream guards them")
    for name in {"__GNUC__", *names}:
        if prefix.count("#define " + name) != 1 or suffix.count("#undef " + name) != 1:
            raise ValueError(f"missing scoped TinyCC definition for {name}")
    for header in set(re.findall(r"^#include (<.*>)", vendor, re.M)) - {"<intrin.h>"}:
        if "#include " + header not in prefix.split("#define __GNUC__")[0] and header not in {
                "<stdint.h>", "<stddef.h>", "<stdbool.h>"}:
            raise ValueError(f"review TinyCC system header {header}")


def language_mapping(table, source):
    lines = [s.strip() for s in source.splitlines() if s.strip()]
    expected = ["import concurrent", "import xllm", 'import "xllm-session" as sessions', "import xhttp", 'import "xhttp-client" as client']
    constants = {}
    types = {k: "c_uint" for k in table["enumerators"]
             if k.startswith(("XWORK_ERROR_", "XWORK_TASK_", "XWORK_EVENT_", "XWORK_RECOVERY_", "XWORK_SCHEDULE_",
                              "XWORK_APPROVAL_", "XWORK_EOL_", "XWORK_RESOURCE_", "XWORK_ARTIFACT_", "XWORK_MCP_", "XWORK_RUN_"))}
    types.update({k: "c_int" for k in table["enumerators"]
                  if k.startswith(("XWORK_RESULT_", "XWORK_PERMISSION_", "XWORK_HOOK_"))})
    types.update({k: "c_uint" for k in table["enumerators"]
                  if k.startswith(("XWORK_RISK_", "XWORK_AGENT_EXTENSION_", "XWORK_MODEL_", "XWORK_SKILL_")) or k in ("XWORK_HOOK_BEFORE_TOOL", "XWORK_HOOK_AFTER_TOOL")})
    for k in table["enumerators"].keys() | table["macros"].keys():
        if k.startswith("XWORK_TOOL_EFFECT_"):
            types[k] = "uint64"
    for k in table["macros"]:
        if re.fullmatch(r"XWORK_VERSION_(MAJOR|MINOR|PATCH)", k):
            types[k] = "c_int"
        if k.startswith(("XWORK_EVENT_", "XWORK_ARTIFACT_READ_", "XWORK_SKILL_", "XWORK_EXECUTOR_")) or k == "XWORK_ABI_VERSION":
            types[k] = "c_uint"
    for line in lines:
        if match := re.fullmatch(r"export const (\w+) (\w+) = (-?\d+)", line):
            kind, k, value = match.groups()
            if k in constants or types.get(k) != kind:
                raise ValueError(f"unexpected xwork constant {line}")
            constants[k] = int(value)
            expected.append(line)
    if constants.keys() != types.keys():
        raise ValueError("missing xwork constants")
    version = single(table["macros"]["XWORK_VERSION_TEXT"])
    match = re.fullmatch(r'define XWORK_VERSION_TEXT "(\d+\.\d+\.\d+)"', version)
    if not match:
        raise ValueError(f"unexpected xwork version: {version}")
    constants["XWORK_VERSION_TEXT"] = match[1]
    expected.append(f'export const string XWORK_VERSION_TEXT = "{match[1]}"')
    records = {key for key, rows in table["records"].items() if any(row["kind"] != "enum" for row in rows)}
    if records != RECORDS.keys():
        raise ValueError(f"unmatched xwork records: {sorted(records ^ RECORDS.keys())}")
    if table["callbacks"].keys() != CALLBACKS.keys():
        raise ValueError("changed xwork callback inventory")
    for name, declaration in CALLBACKS.items():
        if " ".join(single(table["callbacks"][name]).split()) != declaration:
            raise ValueError(f"changed xwork callback {name}")
    record, = table["records"]["xwork_runtime_config"]
    fields = {}
    expected.append('export extern "xwork_runtime_config" struct RuntimeConfig @header("xlang_xwork.h")')
    for field in record["fieldDeclarations"]:
        kind, key = field.split()
        fields[key] = {"size_t": "c_size", "uint32_t": "c_uint"}[kind]
        expected.append(f"{fields[key]} {key}")
    expected.append("end")
    for name, spec in RECORDS.items():
        row, = table["records"][name]
        if row["fieldDeclarations"] != spec.rstrip(";").split(";"):
            raise ValueError(f"changed xwork layout {name}")
    methods = expected_methods()
    if lines != expected + methods:
        raise ValueError("unexpected xwork package declarations")
    mapping = {}
    for owner, declarations in SIGNATURES.items():
        first = next(i for i, line in enumerate(methods) if re.search(rf"\bclass {owner}\b", line))
        members = methods[first + 1:methods.index("end", first)]
        for signature in declarations:
            name = signature.split("(", 1)[0].split()[-1].lstrip("*")
            actual = " ".join(single(table["functions"][name]).split()).replace("( ", "(")
            if actual != f"XRT_API {signature};":
                raise ValueError(f"changed xwork declaration {name}")
            suffix = name.removeprefix("xwork")
            if owner != "Work":
                suffix = suffix.removeprefix(owner)
            if owner == "SkillCatalog":
                suffix = suffix.removeprefix("Skill")
            if suffix == "ScheduleNextOccurrence":
                suffix = "NextOccurrence"
            method = {"Create": "open", "ErrorInit": "open", "Init": "open", "Unit": "close",
                      "CreateWithRuntime": "openWithRuntime", "CreateWithUserMessage": "openWithUserMessage",
                      "ProcessOutputOptionsInit": "open", "Destroy": "close",
                      "Ref": "retain", "Release": "close"}.get(suffix, suffix[0].lower() + suffix[1:])
            entries = [line for line in members if f" {method}(" in line]
            projection = {"xworkTaskSnapshotTaskAt": "statusAt", "xworkTaskSnapshotFind": "statusOf",
                          "xworkEventSnapshotAt": "summaryAt"}.get(name)
            if name == "xworkSkillExpand":
                entries.extend(line for line in members if " expandTemplate(" in line)
            if name == "xworkSkillSearch":
                entries.extend(line for line in members if " searchInto(" in line)
            if name == "xworkSkillInfo":
                # A document exposes the borrowed view as individual reads.
                entries = [line for line in members if line.startswith('extern "xl6WorkSkill')
                           and "@c_const(0)" in line and " expandTemplate(" not in line]
                if len(entries) != 25:
                    raise ValueError("unexpected Skill metadata projections")
            if projection:
                entries.extend(line for line in members if f" {projection}(" in line)
            if name in ("xworkAgentCreate", "xworkAgentCreateWithRuntime"):
                observed = "openObserved" if name == "xworkAgentCreate" else "openObservedWithRuntime"
                reusable = "openWithCallbacks" if name == "xworkAgentCreate" else "openWithRuntimeCallbacks"
                entries.extend(line for line in members if f" {observed}(" in line or f" {reusable}(" in line)
            if not entries or name in mapping:
                raise ValueError(f"missing or duplicate xwork entry {owner}.{method}")
            mapping[name] = dict(c=signature, language=entries, owner=owner)
    for name in ("xworkSkillSearch", "xworkSkillInvoke", "xworkSkillRead"):
        mapping[name]["scope"] = ("Creator-thread policy and resource callbacks. Pages retain the catalog. "
                                  "The host must confine reads to the exact authorized version and directory.")
    for name in ("xworkAgentOptionsInit", "xworkAgentConfigInit", "xworkAgentCreate", "xworkAgentCreateWithRuntime"):
        mapping[name]["scope"] = ("Creator-thread events, permissions, approval, hooks, model routing and extension phases. "
                                  "Scoped model-attempt, route and tool views. Native cleanup stays internal. "
                                  "No replacement agent loop, writable session or raw delegation pointers.")
    for owner in ("Runtime", "Agent"):
        for suffix in ("RegisterTool", "ReplaceToolsBySource"):
            mapping["xwork" + owner + suffix]["scope"] = (
                "V2 writer callbacks on the creator thread. ToolHandler lifetime is explicit. "
                "Owner hooks are internal. No language callback dispatch from native workers.")
    mapping["xworkAgentSetProcessOwner"]["scope"] = (
        "Thread-safe native lease counter and process budget, no language callback on cleanup threads.")
    mapping["xworkRuntimeSetMcpAuthorizationProvider"]["scope"] = (
        "One scoped creator-thread authorization callback per runtime. Native dispatch is installed "
        "at runtime creation so workers never observe a partially updated callback pair.")
    return mapping, constants, fields


def dependency_headers(name, modules, file_hash):
    paths = [f"vendor/{name}.h", "include/xlang_" + name.replace("-", "_") + ".h"]
    if name == "xllm":
        paths.append("include/xllm_time.h")
    inputs = dict(modules=modules, files={p: file_hash(p) for p in paths})
    if name == "xhttp":
        inputs["hostHeader"] = "xhttp_native_host.h"
    return inputs


def verify_work_contract(modules, file_hash, header):
    """A self-consistent kit can still mix XWORK with newer inline dependency code."""
    from stage_xrt_native import header_contract_sha256

    inputs = {name: dependency_headers(name, modules[name], lambda key: file_hash(name + "/" + key))
              for name in DEPENDENCIES}
    expected = header_contract_sha256(file_hash("xwork/vendor/xwork.h"), inputs)
    defines = [line for line in header.splitlines()
               if re.match(r"^\s*#\s*define\s+XL6_XWORK_SHA256\b", line)]
    if defines != [f'#define XL6_XWORK_SHA256 "{expected}"']:
        raise ValueError("xwork: stale dependency header contract, rebuild the XWORK provider")


def check_work_contract(packages):
    modules = {name: json.loads((packages / name / "xlang.package.json").read_bytes())["artifact"]["xrtModules"]
               for name in DEPENDENCIES}
    header = (packages / "xwork/include/xwork_host_sha.h").read_text(encoding="utf8")
    verify_work_contract(modules, lambda key: sha256(packages / key), header)


def audit(xrt, sdk, out):
    lock = json.loads(BASELINE.read_bytes())
    check_object(xrt, lock["revision"], sdk, out / "objects")
    oracle = out / "objects"
    proof = json.loads((oracle / "report.json").read_bytes())
    table = json.loads((oracle / "inventory.json").read_bytes())
    index = json.loads(DEFAULT_OUT.read_bytes())
    if (index["revision"] != lock["revision"] or proof["productTree"] != lock["products"]["xwork"]["tree"]
            or proof["inventorySha256"] != index["products"]["xwork"]["inventorySha256"]
            or sha256(PACKAGE / "vendor/LICENSE") != lock["rootLicense"]["sha256"]):
        raise ValueError("stale xwork inventory or license")
    objects = proof["objects"]
    unit = objects["xl"]
    if unit["providers"] != objects["upstream"]["providers"]:
        raise ValueError("the xlang SDK changed xwork dependencies")
    if unit["coreSha256"] != sha256(sdk / "xrt.h"):
        raise ValueError("the Core SDK changed")
    headers, deps = {}, []
    for name in PEERS:
        pkg = BINDINGS / name
        data = json.loads((pkg / "xlang.package.json").read_bytes())
        header = f"vendor/{name}.h"
        spec = lock["products"][name]["implementationHeader"]
        if sha256(pkg / header) != spec["sha256"] or spec["sha256"] != proof["inputs"][spec["path"]]:
            raise ValueError(f"unexpected implementation for {name}")
        if name == "xwork":
            if (data["name"] != name or data["version"] != "4.0.0" or data["abiVersion"] != "25"
                    or data["dependencies"] != deps):
                raise ValueError("unexpected xwork package identity or dependencies")
            break
        deps.append(dict(name=name, version=data["version"], abiVersion=data["abiVersion"]))
        headers[name] = dependency_headers(name, data["artifact"]["xrtModules"], lambda key: sha256(pkg / key))
        if (name == "xllm" and headers[name]["files"]["include/xllm_time.h"]
                != proof["inputs"]["extlibs/xllm/src/internal/xllm_time.h"]):
            raise ValueError("stale xllm deadline helpers")
    feature = oracle / "extlibs/xwork/include/xwork/features.h"
    modules = re.findall(r"^#define (XRT_MODULE_\w+)", feature.read_text(encoding="utf8"), re.M)
    if modules != data["artifact"]["xrtModules"]:
        raise ValueError("unexpected xwork Core modules")
    source = PACKAGE / "src/xwork.xl"
    mapping, constants, config = language_mapping(table, source.read_text(encoding="utf8"))
    provider_contract((PACKAGE / "vendor/xwork.h").read_text(encoding="utf8"),
                      (PACKAGE / "include/xlang_xwork_data.h").read_text(encoding="utf8"),
                      (PACKAGE / "native/xwork.c").read_text(encoding="utf8"))
    abi = out / "package_abi.c"
    code = declaration_probe(table, {k: v for k, v in constants.items() if isinstance(v, int)},
                             include='#include "xlang_xwork.h"', api="XRT_API")
    for name in ("xwork_error_code", "xwork_event_kind", "xwork_recovery_action", "xwork_task_kind",
                 "xwork_task_state", "xwork_task_wait_mode", "xwork_task_event_kind", "xllm_error_code", "uint32_t",
                 "xwork_schedule_frequency", "xwork_schedule_timezone", "xwork_schedule_fold_policy",
                 "xwork_schedule_misfire_policy", "xwork_schedule_overlap_policy",
                 "xwork_approval_mode", "xwork_eol_policy", "xwork_resource_kind", "xwork_resource_access"):
        code += f"TYPE({name}, unsigned int);\n"
    write_text(abi, code + "TYPE(uint8_t, unsigned char);\nTYPE(xwork_result, int);\nTYPE(int32_t, int);\nTYPE(xwork_tool_effects, uint64_t);\n")
    flags = ["gcc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-O2", "-I", sdk]
    flags.extend("-D" + m for m in sorted(set(modules).union(*(v["modules"] for v in headers.values()))))
    for name in PEERS:
        flags.extend(["-I", BINDINGS / name / "include"])
    run([*flags, "-fsyntax-only", abi], out, dict(os.environ))
    fields = {k: [] if row["kind"] == "enum" else [p for p, _ in field_layout(row["fieldDeclarations"])]
              for k, (row,) in table["records"].items()}
    report = dict(revision=lock["revision"], auditSha256=sha256(oracle / "report.json"),
                  implementationSha256=sha256(PACKAGE / "vendor/xwork.h"), sdkSha256=unit["coreSha256"],
                  headers=headers, linkDependencies={k: unit["providers"][k] for k in DEPENDENCIES if unit["providers"][k]},
                  counts=proof["counts"], codecFields=fields, configFields=config, constants=constants,
                  mapping=mapping, unmapped=sorted(set(unit["exports"]) - mapping.keys()), sourceSha256=sha256(source),
                  probeSha256=sha256(abi), codec=dict(exports=unit["exports"], internal=unit["internalDefinitions"],
                      resident=unit["providers"]["host"], inlineTimer=True,
                      mingwSnprintf="__mingw_snprintf" in unit["other"], mingwVsnprintf="__mingw_vsnprintf" in unit["other"]))
    write_text(out / "report.json", json.dumps(report, indent=2, sort_keys=True) + "\n")
    return report


def check_installed(root):
    check_work_contract(root)
    for name in PEERS:
        pkg, original = root / name, BINDINGS / name
        artifacts(pkg)
        for path in (f"vendor/{name}.h", "vendor/LICENSE"):
            if sha256(pkg / path) != sha256(original / path):
                raise ValueError(f"wrong {name} input {path}")
    for folder in ("examples", "include", "src"):
        for path in (PACKAGE / folder).glob("*"):
            if path.is_file() and sha256(path) != sha256(root / "xwork" / folder / path.name):
                raise ValueError(f"stale xwork file {path}")


def check(xl, out, source):
    if not source:
        check_installed(xl.parent / "extlibs")
    if {f.stem for f in (PACKAGE / "examples").glob("*.xl")} != EXAMPLES.keys():
        raise ValueError("missing xwork example or expectation")
    verify(xl, out, source, 420, source_root=PACKAGE, peers=PEERS, contracts=CONTRACTS,
           examples=EXAMPLES, native_controls=CONTROLS, control_includes=(PACKAGE / "test",))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve(), args.source)
