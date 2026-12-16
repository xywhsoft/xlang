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
}
EXAMPLES = {
    "error_names": "context timeout", "runtime_limits": "64 4096 256", "independent_limits": "3 64",
    "open_runtime": "0 0",
    "retry_limits": "invalid_argument 0",
    "retain_runtime": "0",
    "task_steps": "1 0",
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
    "separate_output": "ok warn",
    "output_budget": "6 4 output_limit",
    "collect_output": "active removed",
    "agent_defaults": "8 4 120000",
    "agent_definition": "invalid_argument ready",
    "agent_offline": "0 0",
    "agent_tools": "read builtin",
    "agent_generation": "read books",
    "agent_driver": "busy ready",
    "watch_tasks": "0 1 0",
}
CONTROLS = {"runtime_control": ("runtime_peer.c", "0")}


SIGNATURES = {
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
    "ToolConcurrencyConfig": [
        "void xworkToolConcurrencyConfigInit(xwork_tool_concurrency_config* pConfig)",
    ],
    "Agent": [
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
        "bool xworkTaskWatchdog(xwork_agent* pAgent, xwork_watchdog_digest* pDigest)",
    ],
}

RECORDS = {
    "xwork_agent_definition_config":
        "uint32_t uSize;uint32_t uAbiVersion;const char* sId;const char* sSystemPrompt;const char* sModel;"
        "const char* sReasoningEffort;xwork_approval_mode eApprovalMode;xwork_eol_policy eEolPolicy;"
        "uint32_t uCommandTimeoutMs;uint32_t uMaxAgentTurns;uint32_t uRepeatedToolBatchLimit;"
        "uint32_t uConsecutiveFailureLimit;uint32_t uMaxManagedTasks;uint32_t uCompletionVerificationRetries;"
        "uint32_t uCompactionQualityRetries;size_t iMaxInlineToolBytes;size_t iMaxCapturedCommandBytes;"
        "bool bRegisterBuiltinTools;bool bAutoSaveSession;bool bAllowArtifactWrites;"
        "bool bRequireVerificationAfterWrite;bool bInjectSystemPrompt;uint32_t uMaxParallelTools;"
        "uint32_t uMaxSubagentDepth;uint32_t uMaxConcurrentSubagents;",
    "xwork_agent_config":
        "xllm_client* pClient;xllm_session* pSession;const char* sWorkspaceRoot;const char* sSystemPrompt;"
        "const char* sSessionPath;const char* sArtifactDirectory;const char* sModel;const char* sReasoningEffort;"
        "xcancel* pCancel;uint64_t uDeadline;xwork_approval_mode eApprovalMode;xwork_approval_fn OnApproval;"
        "void* pApprovalUserData;xwork_permission_fn OnPermission;void* pPermissionUserData;xwork_hook_fn OnHook;"
        "void* pHookUserData;xwork_eol_policy eEolPolicy;xwork_event_fn OnEvent;void* pEventUserData;"
        "xwork_model_complete_fn OnModelComplete;void* pModelUserData;xwork_agent_extension_fn OnExtension;"
        "void* pExtensionUserData;uint32_t uCommandTimeoutMs;uint32_t uMaxAgentTurns;"
        "uint32_t uRepeatedToolBatchLimit;uint32_t uConsecutiveFailureLimit;uint32_t uMaxManagedProcesses;"
        "uint32_t uCompletionVerificationRetries;uint32_t uCompactionQualityRetries;size_t iMaxInlineToolBytes;"
        "size_t iMaxCapturedCommandBytes;bool bRegisterBuiltinTools;bool bAutoSaveSession;"
        "bool bAllowArtifactWrites;bool bRequireVerificationAfterWrite;bool bInjectSystemPrompt;"
        "uint32_t uMaxParallelTools;uint32_t uMaxSubagentDepth;uint32_t uMaxConcurrentSubagents;"
        "void* pOwnerUserData;xwork_agent_owner_retain_fn OnOwnerRetain;"
        "xwork_agent_owner_release_fn OnOwnerRelease;xwork_artifact_store* pArtifactStore;",
    "xwork_agent_options":
        "uint32_t uSize;uint32_t uAbiVersion;xllm_client* pClient;xllm_session* pSession;"
        "const char* sWorkspaceRoot;const char* sSessionPath;const char* sArtifactDirectory;xcancel* pCancel;"
        "uint64_t uDeadline;xwork_approval_fn OnApproval;void* pApprovalUserData;xwork_permission_fn OnPermission;"
        "void* pPermissionUserData;xwork_hook_fn OnHook;void* pHookUserData;xwork_event_fn OnEvent;"
        "void* pEventUserData;xwork_model_complete_fn OnModelComplete;void* pModelUserData;"
        "xwork_agent_extension_fn OnExtension;void* pExtensionUserData;void* pOwnerUserData;"
        "xwork_agent_owner_retain_fn OnOwnerRetain;xwork_agent_owner_release_fn OnOwnerRelease;"
        "xwork_artifact_store* pArtifactStore;",
    "xwork_tool_concurrency_config":
        "uint32_t uSize;uint32_t uAbiVersion;const char* sToolName;bool bParallelSafe;const char* sSerialGroup;",
    "xwork_tool_info":
        "const char* sName;const char* sDescription;const char* sParametersJson;const char* sSource;bool bStrict;"
        "xwork_tool_effects uEffects;uint64_t uCatalogGeneration;bool bDescribesPermissions;"
        "bool bUsesResultWriter;size_t iMaxResultBytes;bool bParallelSafe;const char* sSerialGroup;",
    "xwork_watchdog_digest":
        "bool bShouldWake;uint64_t uNextWakeMs;size_t iRunningTasks;size_t iStalledTasks;"
        "size_t iUncollectedNotices;",
    "xwork_tool_output":
        "char* sContent;bool bSuccess;unsigned char* pImageBytes;size_t iImageSize;char sImageMime[32];",
    "xwork_process_output_options":
        "uint32_t Size;xroot Directory;const char* StdoutPath;const char* StderrPath;size_t InlineBytes;uint64_t MaxBytes;bool FilesFromStart;bool MergeStderr;",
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
        "xwork_event_kind eKind;uint64_t uAgentTurn;uint32_t uAgentDepth;uint64_t uDelegationId;"
        "uint64_t uParentAgentTurn;const char* sText;size_t iTextLength;const char* sToolName;"
        "const char* sToolCallId;const char* sArtifactPath;const char* sModel;"
        "const char* sProviderRequestId;const char* sProviderCode;const char* sProviderMessage;"
        "const char* sFinishReason;const char* sRequestFingerprint;size_t iMessageCount;"
        "size_t iToolDefinitionCount;size_t iResponseToolCallCount;uint32_t uMaxOutputTokens;"
        "uint32_t uHttpStatus;xllm_error_code eModelErrorCode;bool bSuccess;uint32_t uCompactionAttempt;"
        "xllm_compaction_quality tCompactionQuality;xllm_usage tUsage;xllm_diagnostics tDiagnostics;"
        "xllm_session_stats tSessionStats;uint64_t uParentRunId;uint32_t uSchemaVersion;uint64_t uEventId;"
        "int64_t iOccurredAtUs;uint64_t uAgentId;uint64_t uRunId;uint64_t uTaskId;uint64_t uArtifactId;"
        "xwork_tool_effects uEffects;bool bEffectApplied;bool bTextTruncated;bool bMetadataTruncated;"
        "size_t iOriginalTextLength;uint32_t eTaskEvent;uint32_t eTaskKind;uint32_t eTaskState;"
        "uint64_t uTaskRevision;uint32_t eRecoveryAction;bool bRecoveryAutomatic;bool bRecoveryUncertain;"
        "uint64_t uUserMessageSequence;",
}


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
    return [
        'export class Work',
        'static extern "xworkPathIsProtected" @header("xlang_xwork.h") @no_raise @c_cstr(0) func pathIsProtected(string path) as bool',
        ('static extern "xworkRuntimeConfigInit" @header("xlang_xwork.h") @no_raise @c_output(0) func'
         ' runtimeConfigInit() as RuntimeConfig'),
        ('static extern "xworkErrorCodeName" @header("xlang_xwork.h") @no_raise @c_result("cstring") func'
         ' errorCodeName(c_uint code) as string'),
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
        'extern "xworkRuntimeArtifactCount" @no_raise get artifactCount() as c_size',
        'extern "xworkRuntimeMcpServerCount" @no_raise get mcpServerCount() as c_size',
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
        ('extern "xworkTaskSnapshotRelease" @header("xlang_xwork_data.h") @no_raise func'
         ' _dropTaskSnapshot(TaskSnapshot value)'),
        ('export extern "xwork_task_snapshot*" class TaskSnapshot @header("xlang_xwork_data.h")'
         ' @lifetime("owned") @policy("xl6WorkTaskSnapshotPolicy")'),
        'native point handle',
        'extern "xworkTaskSnapshotCount" @no_raise @c_const(0) get count() as c_size',
        ('extern "xworkTaskSnapshotStopRequested" @no_raise @c_const(0) func stopRequested(uint64 taskId) as'
         ' bool'),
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
                 " diagnosticToolCallDropped=bool diagnosticTransportStatus=c_int diagnosticSystemError=c_int"
                 " diagnosticStartedMs=uint64 diagnosticConnectedMs=uint64 diagnosticRequestSentMs=uint64"
                 " diagnosticFirstByteMs=uint64 diagnosticFirstTokenMs=uint64 diagnosticHeadersMs=uint64"
                 " diagnosticCompletedMs=uint64 diagnosticConnectDurationMs=uint64"
                 " diagnosticTimeToFirstByteMs=uint64 diagnosticTransferDurationMs=uint64"
                 " diagnosticTotalDurationMs=uint64 diagnosticRequestBytes=uint64 diagnosticResponseBodyBytes=uint64"
                 " diagnosticContextDeadlineMs=uint64 diagnosticEffectiveTimeoutMs=uint64"
                 " diagnosticTransportError=string diagnosticTransportPhase=string diagnosticContextStatus=string"
                 " diagnosticDialect=string diagnosticIdempotencyKeyPresent=bool"),
        close,
        'end',
        ('extern "xworkEventSnapshotRelease" @header("xlang_xwork_data.h") @no_raise func'
         ' _dropEventSnapshot(EventSnapshot value)'),
        ('export extern "xwork_event_snapshot*" class EventSnapshot @header("xlang_xwork_data.h")'
         ' @lifetime("owned") @policy("xl6WorkEventSnapshotPolicy")'),
        'native point handle',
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
        'extern "iMaxInlineToolBytes" @c_field get maxInlineToolBytes() as c_size',
        'extern "iMaxInlineToolBytes" @c_field let maxInlineToolBytes(c_size value)',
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
        'extern "iMaxInlineToolBytes" @c_field get maxInlineToolBytes() as c_size',
        'extern "iMaxInlineToolBytes" @c_field let maxInlineToolBytes(c_size value)',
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
        'extern "xl6WorkAgentUnregisterTool" @no_raise @c_cstr(0) func unregisterTool(string name, WorkError issue) as bool',
        ('extern "xl6WorkUnregisterSource" @no_raise @c_cstr(0) func unregisterToolsBySource(string source, WorkError issue)'
         ' as ToolRemoval'),
        ('extern "xl6WorkAgentConcurrencyDefault" @no_raise @c_cstr(2) @c_null(4,"const char*") func'
         ' configureToolConcurrency(ToolConcurrencyConfig config, WorkError issue, string name) as bool'),
        ('extern "xl6WorkAgentConcurrency" @no_raise @c_cstr(2) @c_cstr(3) func'
         ' configureToolConcurrency(ToolConcurrencyConfig config, WorkError issue, string name, string serialGroup) as bool'),
        'extern "xl6WorkAgentRunBegin" @no_raise func runBegin(WorkError issue) as bool',
        'extern "xl6WorkAgentRunEnd" @no_raise func runEnd()',
        'extern "xl6WorkAgentCancel" @no_raise func cancel() as bool',
        close,
        'end',
    ]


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
                              "XWORK_APPROVAL_", "XWORK_EOL_"))}
    types.update({k: "c_int" for k in table["enumerators"] if k.startswith("XWORK_RESULT_")})
    for k in table["enumerators"].keys() | table["macros"].keys():
        if k.startswith("XWORK_TOOL_EFFECT_"):
            types[k] = "uint64"
    for k in table["macros"]:
        if re.fullmatch(r"XWORK_VERSION_(MAJOR|MINOR|PATCH)", k):
            types[k] = "c_int"
        if k.startswith(("XWORK_EVENT_", "XWORK_ARTIFACT_READ_")) or k == "XWORK_ABI_VERSION":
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
            name = signature.split("(", 1)[0].split()[-1]
            actual = " ".join(single(table["functions"][name]).split()).replace("( ", "(")
            if actual != f"XRT_API {signature};":
                raise ValueError(f"changed xwork declaration {name}")
            suffix = name.removeprefix("xwork")
            if owner != "Work":
                suffix = suffix.removeprefix(owner)
            if suffix == "ScheduleNextOccurrence":
                suffix = "NextOccurrence"
            method = {"Create": "open", "ErrorInit": "open", "Init": "open", "Unit": "close",
                      "CreateWithRuntime": "openWithRuntime",
                      "ProcessOutputOptionsInit": "open", "Destroy": "close",
                      "Ref": "retain", "Release": "close"}.get(suffix, suffix[0].lower() + suffix[1:])
            entries = [line for line in members if f" {method}(" in line]
            if not entries or name in mapping:
                raise ValueError(f"missing or duplicate xwork entry {owner}.{method}")
            mapping[name] = dict(c=signature, language=entries, owner=owner)
    for name in ("xworkAgentOptionsInit", "xworkAgentConfigInit", "xworkAgentCreate", "xworkAgentCreateWithRuntime"):
        mapping[name]["scope"] = ("Native default callbacks and owner retention. Custom agent callbacks and "
                                  "caller-supplied owner hooks are not exposed in this profile.")
    return mapping, constants, fields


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
            if (data["name"] != name or data["version"] != "3.11.0" or data["abiVersion"] != "10"
                    or data["dependencies"] != deps):
                raise ValueError("unexpected xwork package identity or dependencies")
            break
        deps.append(dict(name=name, version=data["version"], abiVersion=data["abiVersion"]))
        paths = [header, "include/xlang_" + name.replace("-", "_") + ".h"]
        if name == "xllm":
            paths.append("include/xllm_time.h")
            if sha256(pkg / paths[-1]) != proof["inputs"]["extlibs/xllm/src/internal/xllm_time.h"]:
                raise ValueError("stale xllm deadline helpers")
        headers[name] = dict(modules=data["artifact"]["xrtModules"], files={p: sha256(pkg / p) for p in paths})
        if name == "xhttp":
            headers[name]["hostHeader"] = "xhttp_native_host.h"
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
    code = declaration_probe(table, constants, include='#include "xlang_xwork.h"', api="XRT_API")
    for name in ("xwork_error_code", "xwork_event_kind", "xwork_recovery_action", "xwork_task_kind",
                 "xwork_task_state", "xwork_task_wait_mode", "xwork_task_event_kind", "xllm_error_code", "uint32_t",
                 "xwork_schedule_frequency", "xwork_schedule_timezone", "xwork_schedule_fold_policy",
                 "xwork_schedule_misfire_policy", "xwork_schedule_overlap_policy",
                 "xwork_approval_mode", "xwork_eol_policy"):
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
           examples=EXAMPLES, native_controls=CONTROLS)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    args = parser.parse_args()
    check(args.xl.resolve(), args.out.resolve(), args.source)
