#ifndef XLLM_SESSION_API_H
#define XLLM_SESSION_API_H

#include <xllm-session/features.h>
#include <xllm/features.h>
#include <xrt.h>

#if defined(XLLM_SESSION_FEATURE_XLLM_SESSION)

#if !defined(XRT_FEATURE_FILE_ROOT)
#error "xllm-session requires file_root (XRT_FEATURE_FILE_ROOT)"
#endif
#if !defined(XRT_FEATURE_FILE_LOCK)
#error "xllm-session requires file_lock (XRT_FEATURE_FILE_LOCK)"
#endif
#if !defined(XRT_FEATURE_CRYPTO_SHA256)
#error "xllm-session requires crypto_sha256 (XRT_FEATURE_CRYPTO_SHA256)"
#endif
#if !defined(XRT_FEATURE_ONCE)
#error "xllm-session requires once (XRT_FEATURE_ONCE)"
#endif

/* The selected product requires its complete declared dependency set. */
#if !defined(XLLM_FEATURE_XLLM)
#error "xllm-session requires xllm (XLLM_FEATURE_XLLM)"
#endif
#if !defined(XRT_FEATURE_JSONL_READ)
#error "xllm-session requires jsonl_read (XRT_FEATURE_JSONL_READ)"
#endif
#if !defined(XRT_FEATURE_FILE_WHOLE)
#error "xllm-session requires file_whole (XRT_FEATURE_FILE_WHOLE)"
#endif
#if !defined(XRT_FEATURE_DIR)
#error "xllm-session requires dir (XRT_FEATURE_DIR)"
#endif
#if !defined(XRT_FEATURE_PATH)
#error "xllm-session requires path (XRT_FEATURE_PATH)"
#endif
#if !defined(XRT_FEATURE_RANDOM_SECURE)
#error "xllm-session requires random_secure (XRT_FEATURE_RANDOM_SECURE)"
#endif


/* Flat XS/TCC consumers use the mechanically exported SDK declarations. */
#include <xllm.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xllm_session xllm_session;
typedef struct xllm_compaction xllm_compaction;
typedef struct xllm_session_snapshot xllm_session_snapshot;

#define XLLM_SESSION_VERSION_MAJOR 4
#define XLLM_SESSION_VERSION_MINOR 0
#define XLLM_SESSION_VERSION_PATCH 0
#define XLLM_SESSION_VERSION_PRERELEASE ""
#define XLLM_SESSION_PERSISTENCE_SCHEMA_VERSION 7u
#define XLLM_SESSION_VERSION_STRING "4.0.0"
#define XLLM_SESSION_ABI_VERSION 7u
#define XLLM_SESSION_BUDGET_ABI_VERSION 1u

#define XLLM_SESSION_ENTRY_PINNED     0x00000001u
#define XLLM_SESSION_ENTRY_SYNTHETIC  0x00000002u

#define XLLM_SESSION_DEFAULT_CONTEXT_WINDOW_TOKENS 204800ull
#define XLLM_SESSION_DEFAULT_MAX_OUTPUT_TOKENS     131072u

/* Journal acknowledgement policy. APPEND means the complete record reached
 * the OS file API; FLUSH additionally requires xrtFlush (FlushFileBuffers /
 * fsync) before the mutation is published in memory. */
typedef enum xllm_session_durability {
    XLLM_SESSION_DURABILITY_APPEND = 0,
    XLLM_SESSION_DURABILITY_FLUSH = 1
} xllm_session_durability;

/* Legacy (durable style) summary sections; kept for hosts that pin them. */
#define XLLM_COMPACTION_SECTION_OBJECTIVE          (1u << 0)
#define XLLM_COMPACTION_SECTION_CONSTRAINTS        (1u << 1)
#define XLLM_COMPACTION_SECTION_ARCHITECTURE       (1u << 2)
#define XLLM_COMPACTION_SECTION_COMPLETED          (1u << 3)
#define XLLM_COMPACTION_SECTION_REPOSITORY_STATE   (1u << 4)
#define XLLM_COMPACTION_SECTION_VERIFICATION       (1u << 5)
#define XLLM_COMPACTION_SECTION_OPEN_ISSUES        (1u << 6)
#define XLLM_COMPACTION_SECTION_NEXT_ACTIONS       (1u << 7)
#define XLLM_COMPACTION_SECTION_ALL                0x000000ffu

/* Default (coding style, Pi) summary sections. */
#define XLLM_COMPACTION_SECTION_GOAL                (1u << 8)
#define XLLM_COMPACTION_SECTION_PREFERENCES         (1u << 9)
#define XLLM_COMPACTION_SECTION_PROGRESS            (1u << 10)
#define XLLM_COMPACTION_SECTION_KEY_DECISIONS       (1u << 11)
#define XLLM_COMPACTION_SECTION_NEXT_STEPS          (1u << 12)
#define XLLM_COMPACTION_SECTION_CRITICAL_CONTEXT    (1u << 13)
#define XLLM_COMPACTION_SECTION_PI_ALL              0x00003f00u

typedef struct xllm_session_config {
    uint64_t uContextWindowTokens;
    uint32_t uMaxOutputTokens;
    /* Minimum output room protected from input growth; 0 selects a dynamic default. */
    uint32_t uOutputReserveTokens;
    uint32_t uSafetyReserveTokens;
    uint32_t uRecentTurnsToKeep;
    uint32_t uSummaryMaxTokens; /* optional quality gate; 0 = no summary token cap */
    uint32_t uSummaryMinTokens;
    uint32_t uCompactionRequiredSections;
    double fCompactTrigger;         /* NaN and infinity reject session creation */
    uint32_t uKeepRecentTokens;      /* tail-window cut budget; 0 = derived min(20000, window/4) */
    uint32_t uSummaryMaxBytes;       /* optional quality gate; 0 = no summary byte cap */
    uint32_t uUserMessageCapBytes;   /* user message byte cap at Add time; 0 = unlimited */
    uint64_t uJournalMaxBytes;       /* journal replay budget; 0 = 64 MiB */
    const char* sSummaryStyle;       /* NULL/"coding" = Pi coding, "general", "durable"; copied by Create */
    /* Provider window semantics. Zero/UNSPECIFIED preserve the legacy shared
     * context behavior and derive max input from the context window. */
    xllm_window_mode eWindowMode;
    uint64_t uMaxInputTokens;
    xllm_session_durability eJournalDurability;
} xllm_session_config;

typedef struct xllm_session_budget {
    uint32_t uSize;
    uint32_t uAbiVersion;
    xllm_window_mode eWindowMode;
    uint32_t uReserved0;
    uint64_t uContextWindowTokens;
    uint64_t uMaxInputTokens;
    uint64_t uInputBudgetTokens;
    uint32_t uMaxOutputTokens;
    uint32_t uOutputReserveTokens;
    uint32_t uSafetyReserveTokens;
    uint32_t uSummaryMaxTokens;
    uint32_t uReserved[4];
} xllm_session_budget;

typedef enum xllm_session_pressure {
    XLLM_SESSION_PRESSURE_NONE = 0,
    XLLM_SESSION_PRESSURE_COMPACT,
    XLLM_SESSION_PRESSURE_OVERFLOW
} xllm_session_pressure;

/* Durable ledger lifecycle. Transient model/compaction phases are never
 * inferred by callers: the owning writer moves them through the APIs below.
 * A session has one writer; immutable snapshots (introduced separately) are
 * the cross-thread read surface. */
typedef enum xllm_session_state {
    XLLM_SESSION_STATE_IDLE = 0,
    XLLM_SESSION_STATE_USER_APPENDED,
    XLLM_SESSION_STATE_MODEL_IN_FLIGHT,
    XLLM_SESSION_STATE_TOOLS_PENDING,
    XLLM_SESSION_STATE_TOOLS_PARTIAL,
    XLLM_SESSION_STATE_TURN_COMPLETE,
    XLLM_SESSION_STATE_COMPACTION_PREPARED,
    XLLM_SESSION_STATE_COMPACTION_IN_FLIGHT,
    XLLM_SESSION_STATE_COMPACTION_COMMITTING,
    XLLM_SESSION_STATE_RECOVERY_REQUIRED,
    XLLM_SESSION_STATE_CORRUPT
} xllm_session_state;

typedef struct xllm_session_stats {
    uint64_t uContextWindowTokens;
    uint64_t uInputBudgetTokens;
    uint64_t uOutputReserveTokens;
    uint64_t uActiveTokens;       /* local estimate of visible messages plus tool definitions */
    uint64_t uToolTokens;         /* local schema estimate, included once in uActiveTokens */
    uint64_t uDemandTokens;       /* exact fill plus growth when known, otherwise uActiveTokens */
    uint64_t uRequestConditions;  /* bound route, options and tools; zero before first binding */
    uint64_t uWindowGeneration;   /* stable across appends, snapshots and recovery */
    bool bCacheReadReported;
    uint64_t uCompactThresholdTokens;
    uint64_t uCompactedThroughSequence;
    uint64_t uCurrentTurn;
    uint64_t uEntryCount;
    uint64_t uCompactionCount;
    uint64_t uJournalSequence;
    uint32_t uNextMaxOutputTokens;
    uint32_t uPendingToolCalls;
    bool bJournalEnabled;
    xllm_session_pressure ePressure;
    uint64_t uFillExact;            /* last observed prompt+output tokens; UINT64_MAX when unknown */
    uint64_t uIncrementMax;         /* estimated actual growth since last usage (tokens) */
    uint64_t uCachedInputTokens;    /* last observed provider cache hit (observation only) */
    uint64_t uSummaryTokensExact;   /* current summary cost: meta-call output tokens */
    uint32_t uSummaryGeneration;    /* summary generation; +1 per compaction */
    bool bFillExactValid;           /* valid usage anchor, retained by checkpoint/recovery */
    xllm_window_mode eWindowMode;
    uint64_t uMaxInputTokens;
    uint32_t uMaxOutputTokens;
    uint32_t uSafetyReserveTokens;
} xllm_session_stats;

typedef struct xllm_compaction_quality {
    uint32_t uRequiredSections;
    uint32_t uPresentSections;
    uint32_t uMissingSections;
    uint32_t uMinimumSummaryTokens;
    uint32_t uMaximumSummaryTokens;
    uint64_t uSourceTokens;
    uint64_t uSummaryTokens;
    bool bAccepted;
    size_t uSummaryBytes;
    size_t uMaximumSummaryBytes;
} xllm_compaction_quality;

/* Borrowed view into an unresolved assistant tool call. The strings remain
 * valid until the session is mutated or destroyed. */
typedef struct xllm_pending_tool_call {
    uint64_t uTurn;
    uint64_t uAssistantSequence; /* one batch, independent of result completion order */
    uint64_t uIssuedWindow;      /* unchanged by later profile switches */
    const char* sId;
    const char* sName;
    const char* sArgumentsJson;
} xllm_pending_tool_call;

typedef struct xllm_session_tail {
    uint64_t uTurn;
    xllm_role eRole;
    bool bHasMessage;
} xllm_session_tail;

/* Host-scoped immutable originals, independent of the model text. Keys
 * are opaque to the ledger. Hosts must revalidate scope and permissions
 * before resolving them. A batch can bind 32 pairs of
 * terminal streams plus its own saved envelope. */
#define XLLM_SESSION_MAX_RESULT_ASSETS 65u
typedef struct xllm_session_asset {
    char sKey[256];
    char sSha256[65];
    uint64_t uBytes;
} xllm_session_asset;

/* Opaque delivery identities accompany the exact message that starts or
 * consumes asynchronous work. xwork interprets them, never the provider. */
#define XLLM_SESSION_MAX_DELIVERIES 32u
typedef struct xllm_session_delivery {
    char sId[65];
    uint64_t uTaskId;
    bool bIssued;
} xllm_session_delivery;

/* Optional provenance for tool text, never sent as a provider field. A
 * complete source stores its byte span in sContent. A shorter reference
 * points directly to one active complete source and has an empty span. */
typedef struct xllm_session_result_ref {
    char sSourceId[65]; /* lowercase SHA-256 of the host-defined source and range */
    uint64_t uBaseSequence; /* zero identifies a complete source */
    uint64_t uBodyStart;
    uint64_t uBodyBytes;
    size_t iAssetCount;
    const xllm_session_asset* pAssets; /* borrowed on append, ledger-owned on inspection */
    size_t iDeliveryCount;
    const xllm_session_delivery* pDeliveries; /* same lifetime as pAssets */
} xllm_session_result_ref;

/* Raw retained ledger view, including entries hidden by compaction.
 * Initialize iSize. Strings, parts and tool calls are borrowed and must not be
 * modified. Every view is invalidated by any session mutation or destruction.
 * This is a writer-thread inspection surface, not a cross-thread snapshot. */
typedef struct xllm_session_entry_view {
    size_t iSize;
    uint64_t uSequence;
    uint64_t uTurn;
    uint32_t uFlags;
    const xllm_message* pMessage;
    bool bActive;
    const xllm_session_result_ref* pResultRef;
} xllm_session_entry_view;

/* Rolling summary object (Pi CompactionEntry with exact meta-call usage). */
typedef struct xllm_session_summary {
    const char* sText;              /* borrowed from the session */
    uint64_t uThroughSequence;
    uint32_t uGeneration;
    uint64_t uPromptTokensAtBirth;
    uint64_t uOutputTokensAtBirth;
} xllm_session_summary;

/* ------------------------------------------------------------------ */
/* Asset ledger (pi: the conversation compacts, the ledger does not).   */
/*                                                                      */
/* Hosts note files as tools touch them; entries dedup by exact path.   */
/* The ledger survives compaction, rides the compaction prompt as       */
/* context, renders appended to the summary bridge, and persists in     */
/* the snapshot and journal.                                            */
/* ------------------------------------------------------------------ */

typedef struct xllm_file_ledger {
    const char* const* psReadFiles;     /* borrowed until the next note */
    size_t iReadFileCount;
    const char* const* psModifiedFiles; /* borrowed until the next note */
    size_t iModifiedFileCount;
} xllm_file_ledger;

XRT_API bool xllmSessionNoteFileRead(xllm_session* pSession, const char* sPath);
XRT_API bool xllmSessionNoteFileModified(xllm_session* pSession, const char* sPath);
XRT_API bool xllmSessionGetFileLedger(const xllm_session* pSession, xllm_file_ledger* pLedger);

/* ------------------------------------------------------------------ */
/* Compaction strategy table (D10): per-stage NULL = built-in default. */
/* ------------------------------------------------------------------ */

typedef struct xllm_compaction_plan {
    uint64_t uThroughSequence;      /* complete-turn candidates = (previous through, this value] */
    uint64_t uPrefixThroughSequence; /* split-turn prefix upper bound; 0 = no split (default).
                                      * Set when the retained-window-start turn alone exceeds the
                                      * keep-recent budget: entries (uThroughSequence, this value]
                                      * are that turn's prefix, summarized separately. */
    uint32_t uReserved[3];
} xllm_compaction_plan;

struct xllm_session_stats;

typedef struct xllm_compaction_ops {
    /* Cut point: pick the candidate range ending sequence (pair-complete). */
    bool (*pPlan)(xllm_session*, uint64_t uPrevThrough,
        xllm_compaction_plan* pPlan, void* pUserData);
    /* Serialize candidates (uFrom exclusive, uTo inclusive) into a NUL-terminated
     * malloc'd text; the session frees it with free(). */
    bool (*pSerialize)(xllm_session*, uint64_t uFrom, uint64_t uTo,
        char** psText, void* pUserData);
    /* Build the summarizer prompt from the previous summary and serialized
     * candidates; malloc'd result. */
    bool (*pBuildPrompt)(xllm_session*, const char* sPrevSummary,
        const char* sCandidates, char** psPrompt, void* pUserData);
    /* Quality gate; fills *pQuality and returns acceptance in bAccepted. */
    bool (*pEvaluate)(xllm_session*, const char* sSummary,
        xllm_compaction_quality* pQuality, void* pUserData);
    /* Read-only commit notification. */
    void (*pOnCommitted)(xllm_session*, const xllm_session_summary*, void* pUserData);
    void* pUserData;
    uint32_t uReserved[4];
} xllm_compaction_ops;

XRT_API const xllm_compaction_ops* xllmSessionDefaultCompactionOps(void);
XRT_API bool xllmSessionSetCompactionOps(xllm_session*, const xllm_compaction_ops* pOps /* NULL = default */);

/* ------------------------------------------------------------------ */
/* Observation hooks. Borrowed; not persisted; fork inherits. */
/* ------------------------------------------------------------------ */

typedef enum xllm_session_event_type {
    XLLM_SESSION_EVENT_TURN_BEGIN = 1,
    XLLM_SESSION_EVENT_TURN_END,
    XLLM_SESSION_EVENT_ENTRY_ADDED,
    XLLM_SESSION_EVENT_FILL_UPDATED,
    XLLM_SESSION_EVENT_PRESSURE_CHANGED,
    XLLM_SESSION_EVENT_COMPACT_PREPARE,
    XLLM_SESSION_EVENT_COMPACT_PLAN,
    XLLM_SESSION_EVENT_COMPACT_PROMPT,
    XLLM_SESSION_EVENT_COMPACT_EVALUATE,
    XLLM_SESSION_EVENT_COMPACT_COMMIT,
    XLLM_SESSION_EVENT_COMPACT_ABORT,
    XLLM_SESSION_EVENT_JOURNAL_RECORD,
    XLLM_SESSION_EVENT_CHECKPOINT_SAVED,
    XLLM_SESSION_EVENT_SESSION_RECOVERED,
    XLLM_SESSION_EVENT_SESSION_FORKED,
    XLLM_SESSION_EVENT_SESSION_TRUNCATED,
    XLLM_SESSION_EVENT_SESSION_CLEARED
} xllm_session_event_type;

typedef struct xllm_session_event {
    xllm_session_event_type eType;
    uint64_t uTurn;
    uint64_t uSeqFrom;
    uint64_t uSeqTo;
    const xllm_session_stats* pStats;   /* stack snapshot; valid only during the callback */
    const char* sText;                  /* optional: summary preview / stage label */
} xllm_session_event;

typedef struct xllm_session_hooks {
    /* Pure observation; return value ignored. */
    void (*pOnEvent)(xllm_session*, const xllm_session_event* pEvent, void* pUserData);
    void* pUserData;
    uint32_t uReserved[4];
} xllm_session_hooks;

XRT_API bool xllmSessionSetHooks(xllm_session*, const xllm_session_hooks* pHooks /* NULL = remove */);

XRT_API void xllmSessionConfigInit(xllm_session_config*);
/* Initialize an effective session config from a validated, borrowed model
 * profile. The profile is not retained and may be released after return. */
XRT_API bool xllmSessionConfigInitFromProfile(xllm_session_config*,
    const xllm_model_profile* pProfile, xllm_error* pError);
XRT_API void xllmSessionBudgetInit(xllm_session_budget* pBudget);
XRT_API uint64_t xllmSessionComputeSafetyReserve(uint64_t uContextWindowTokens);
XRT_API uint32_t xllmSessionComputeOutputReserve(uint64_t uContextWindowTokens, uint32_t uMaxOutputTokens);
XRT_API uint64_t xllmEstimateTextTokens(const char* sText);
XRT_API uint64_t xllmEstimateMessageTokens(const xllm_message* pMessage);

XRT_API xllm_session* xllmSessionCreate(const xllm_session_config* pConfig, xllm_error* pError);
/* pOverrides, when non-NULL, must start from ConfigInit. Zero/UNSPECIFIED
 * limit fields inherit the provider profile; non-zero limits may narrow but
 * never exceed or change that profile. */
XRT_API xllm_session* xllmSessionCreateForProfile(const xllm_session_config* pOverrides,
    const xllm_model_profile* pProfile, xllm_error* pError);
/* Single-writer model switch on a stable session. Replaces model window/input/
 * output limits and reserves, retaining messages, summaries, tool pairs, paths,
 * journal attachment and other policies. Overrides follow CreateForProfile.
 * The journal records profile changes before publication.
 * Save/Checkpoint persists the limits. Hosts owning model selection must apply
 * their committed profile after Recover, before rendering/dispatching requests.
 * Exact usage from the previous model is invalidated. A smaller window is
 * handled by ordinary rendering/compaction, never by deleting the ledger. */
XRT_API bool xllmSessionApplyProfile(xllm_session* pSession,
    const xllm_session_config* pOverrides,
    const xllm_model_profile* pProfile, xllm_error* pError);
XRT_API xllm_session* xllmSessionFork(const xllm_session* pSession, xllm_error* pError);
/* Branch from an exact retained message sequence. Zero creates an empty
 * branch. A non-zero boundary must exist, must not precede the current
 * compaction/truncation floor, and must not split a completed tool pair.
 * The child has a fresh runtime identity and no journal attachment/history. */
XRT_API xllm_session* xllmSessionForkAt(const xllm_session* pSession,
    uint64_t uThroughSequence, xllm_error* pError);
XRT_API void xllmSessionDestroy(xllm_session* pSession);
XRT_API bool xllmSessionGetConfig(const xllm_session* pSession, xllm_session_config* pConfig);
/* Legacy mutators such as BeginTurn/AddMessage return only a scalar status.
 * When their write-ahead journal fails, this getter copies the last owned,
 * structured persistence error (including operation/path/XRT cause). */
XRT_API bool xllmSessionGetLastPersistenceError(const xllm_session* pSession,
    xllm_error* pError);
XRT_API bool xllmSessionGetBudget(const xllm_session* pSession, xllm_session_budget* pBudget);
XRT_API xllm_session_state xllmSessionGetState(const xllm_session* pSession);
XRT_API const char* xllmSessionStateName(xllm_session_state eState);

/* Multiple user inputs may precede the next assistant turn. */
XRT_API uint64_t xllmSessionBeginTurn(xllm_session* pSession);
XRT_API uint64_t xllmSessionCurrentTurn(const xllm_session* pSession);
/* Stable non-secret ledger identity. A fork gets a new identity. Restore
 * rejects journals belonging to a different branch even at equal sequences.
 * The returned 32 lowercase hex characters live as long as the session. */
XRT_API const char* xllmSessionBranchId(const xllm_session* pSession);
XRT_API uint64_t xllmSessionLastSequence(const xllm_session* pSession);
/* No allocation, rendering, callbacks or persistence. NULL counts as zero.
 * EntryAt requires a stable, single-writer source. Size mismatch leaves the
 * output untouched; other failures clear it except iSize. Index is zero-based.
 * Returned order is retained sequence order; it is not a model request. */
XRT_API size_t xllmSessionEntryCount(const xllm_session* pSession);
XRT_API bool xllmSessionEntryAt(const xllm_session* pSession, size_t iIndex,
    xllm_session_entry_view* pEntry);
/* Remove every message after the exact retained boundary. Zero is Clear.
 * The operation is write-ahead journaled before its no-fail memory commit. */
XRT_API bool xllmSessionTruncateAfter(xllm_session* pSession,
    uint64_t uThroughSequence, xllm_error* pError);
/* Reset conversation, summary, governance observations and file ledger while
 * preserving config, observers and journal attachment. */
XRT_API bool xllmSessionClear(xllm_session* pSession, xllm_error* pError);
/* Explicit boundary for hosts that dispatch xllm themselves. A successful
 * response is completed by xllmSessionAddAssistantResponse(); failed or
 * cancelled calls must use AbortModelCall() before retrying/mutating. */
XRT_API bool xllmSessionBeginModelCall(xllm_session* pSession, xllm_error* pError);
/* Bind a borrowed request after routing, before sending. A different identity
 * invalidates exact usage and the serialization stamp. The ledger is unchanged.
 * On failure abort the model claim before attempting compaction or recovery. */
XRT_API bool xllmSessionBindRequest(xllm_session* pSession, xllm_request* pView,
    const xllm_request_conditions* pConditions, xllm_error* pError);
XRT_API bool xllmSessionAbortModelCall(xllm_session* pSession, xllm_error* pError);
XRT_API bool xllmSessionAddMessage(xllm_session* pSession, uint64_t uTurn, const xllm_message* pMessage, uint32_t uFlags);
XRT_API bool xllmSessionAddText(xllm_session* pSession, uint64_t uTurn, xllm_role eRole, const char* sContent, uint32_t uFlags);

/* Borrowed newest PINNED system text, or NULL; invalidated by mutation or
 * destruction. Read on the session's single-writer path. */
XRT_API const char* xllmSessionGetSystemPrompt(const xllm_session* pSession);

/* Idempotent pinned identity: appends a PINNED system entry when none exists
 * and no-ops when the newest pinned system text is unchanged. A changed text
 * appends a new pinned entry; rendering shows only the newest pinned system
 * message, so identity upgrades stay append-only (the journal records them)
 * without stacking blocks. The host owns identity; nothing here injects one. */
XRT_API bool xllmSessionSetSystemPrompt(xllm_session* pSession, const char* sText, xllm_error* pError);
XRT_API bool xllmSessionAddAssistantResponse(xllm_session* pSession, uint64_t uTurn, const xllm_response* pResponse);
XRT_API bool xllmSessionAddToolResult(xllm_session* pSession, uint64_t uTurn, const char* sToolCallId,
    const char* sContent, const xllm_session_result_ref* pResultRef);
/* Tool result with an image attachment (read passthrough): the text stays
 * the tool message content, the image rides as an IMAGE part. */
XRT_API bool xllmSessionAddToolResultWithImage(xllm_session* pSession, uint64_t uTurn,
    const char* sToolCallId, const char* sContent,
    const unsigned char* pImageBytes, size_t iImageSize, const char* sImageMime,
    const xllm_session_result_ref* pResultRef);

/* Append retrieved reference material (search results, notes, fetched docs)
 * as a synthetic user entry wrapped in the untrusted-reference frame, so
 * instructions hidden inside the content cannot override host policy.
 * sSource may be NULL; when present it is recorded as a provenance line.
 * Optional assets retain original reports independently of the preview.
 * A reference entry never participates in read-range deduplication. */
XRT_API bool xllmSessionAddReference(xllm_session* pSession, uint64_t uTurn,
    const char* sSource, const char* sContent, const xllm_session_result_ref* pAssets);

/* Exact-feedback channel: records server usage and refreshes governance.
 * xllmSessionAddAssistantResponse calls this automatically. */
XRT_API bool xllmSessionRecordUsage(xllm_session* pSession, const xllm_usage* pUsage);

/* Latest active conversation message. System context updates are excluded;
 * a system-only session returns success with bHasMessage=false. */
XRT_API bool xllmSessionGetTail(const xllm_session* pSession, xllm_session_tail* pTail);
XRT_API size_t xllmSessionPendingToolCallCount(const xllm_session* pSession);
/* Borrow the latest still-open operation. Workers may look it up concurrently
 * while the ledger is read-only. A committed result closes the matching ID. */
XRT_API bool xllmSessionFindPendingToolCall(const xllm_session* pSession, uint64_t uTurn,
    const char* sToolCallId, xllm_pending_tool_call* pCall);
XRT_API bool xllmSessionPendingToolCallAt(const xllm_session* pSession, size_t iIndex, xllm_pending_tool_call* pCall);

XRT_API bool xllmSessionGetStats(const xllm_session* pSession, xllm_session_stats* pStats);
XRT_API bool xllmSessionBuildRequest(const xllm_session* pSession, xllm_request* pRequest, xllm_error* pError);
/* Borrowed-view variant (改造 A): plain ledger entries enter the request as
 * shallow copies pointing into the ledger — zero per-message allocations.
 * Messages, including the frozen summary, borrow immutable storage.
 * The request must not outlive the session or span a session mutation. */
XRT_API bool xllmSessionBuildRequestView(const xllm_session* pSession, xllm_request* pRequest, xllm_error* pError);
XRT_API bool xllmSessionGetSummary(const xllm_session* pSession, xllm_session_summary* pSummary);

/* Immutable cross-thread read surface. Create must run on the session's
 * single-writer path while the ledger is in a stable state. The returned
 * snapshot owns every string, message and ledger entry it exposes; it never
 * borrows the source session, hooks, journal path or cancellation
 * state. Once published, its getters and BuildRequest may run concurrently.
 * Borrowed pointers returned by snapshot getters remain valid until the last
 * snapshot reference is released. */
XRT_API xllm_session_snapshot* xllmSessionSnapshotCreate(
    const xllm_session* pSession, xllm_error* pError);
/* Retain requires the caller to already own a live reference. It returns NULL
 * only for NULL or a saturated reference count. */
XRT_API xllm_session_snapshot* xllmSessionSnapshotRetain(xllm_session_snapshot* pSnapshot);
XRT_API void xllmSessionSnapshotRelease(xllm_session_snapshot* pSnapshot);
XRT_API bool xllmSessionSnapshotGetConfig(const xllm_session_snapshot* pSnapshot,
    xllm_session_config* pConfig);
XRT_API bool xllmSessionSnapshotGetBudget(const xllm_session_snapshot* pSnapshot,
    xllm_session_budget* pBudget);
XRT_API xllm_session_state xllmSessionSnapshotGetState(const xllm_session_snapshot* pSnapshot);
XRT_API uint64_t xllmSessionSnapshotCurrentTurn(const xllm_session_snapshot* pSnapshot);
XRT_API bool xllmSessionSnapshotGetTail(const xllm_session_snapshot* pSnapshot,
    xllm_session_tail* pTail);
XRT_API size_t xllmSessionSnapshotPendingToolCallCount(const xllm_session_snapshot* pSnapshot);
XRT_API bool xllmSessionSnapshotPendingToolCallAt(const xllm_session_snapshot* pSnapshot,
    size_t iIndex, xllm_pending_tool_call* pCall);
XRT_API bool xllmSessionSnapshotGetStats(const xllm_session_snapshot* pSnapshot,
    xllm_session_stats* pStats);
XRT_API bool xllmSessionSnapshotGetSummary(const xllm_session_snapshot* pSnapshot,
    xllm_session_summary* pSummary);
XRT_API bool xllmSessionSnapshotGetFileLedger(const xllm_session_snapshot* pSnapshot,
    xllm_file_ledger* pLedger);
/* Produces a fully owned request with runtime-only pointers stripped. The
 * destination must have been initialized with xllmRequestInit; success
 * replaces its current contents atomically. An overflowed source can still
 * be snapshotted for UI/inspection, but this call then returns the captured
 * protocol error until a newer snapshot is published. */
XRT_API bool xllmSessionSnapshotBuildRequest(const xllm_session_snapshot* pSnapshot,
    xllm_request* pRequest, xllm_error* pError);

/*
 * A compaction object is a transaction: prepare selects a safe prefix and
 * builds a summarizer prompt; commit advances the checkpoint only after a
 * valid summary was obtained. Destroying it without commit aborts safely.
 */
/* tCause.sOperation for a session with no safely compactable history. */
#define XLLM_SESSION_COMPACTION_NO_PREFIX "compaction.no_safe_prefix"
XRT_API xllm_compaction* xllmSessionPrepareCompaction(xllm_session* pSession, bool bForce, xllm_error* pError);
/* Select a smaller pair-complete prefix if the prompt cannot fit. Zero uses
 * the session input budget; callers reserve their own system/correction
 * messages first. Failure leaves history unchanged, including large inputs. */
XRT_API xllm_compaction* xllmSessionPrepareCompactionWithBudget(xllm_session* pSession, bool bForce, uint64_t uPromptBudgetTokens, xllm_error* pError);
/* Mark the externally executed summary call as started. Compatibility auto
 * compaction calls this internally. Destroying an uncommitted transaction
 * aborts it and restores the prior session state. */
XRT_API bool xllmCompactionBegin(xllm_compaction* pCompaction, xllm_error* pError);
/* Abort a prepared or in-flight transaction and restore the exact stable
 * session state captured by Prepare. The compaction object becomes detached
 * and remains valid only for getters and Destroy. */
XRT_API bool xllmCompactionAbort(xllm_compaction* pCompaction, xllm_error* pError);
/* Preserve original roles, scoped items and tool pairs. Budget excludes tool
 * definitions and the host instruction. Build produces an owned snapshot. */
XRT_API xllm_compaction* xllmSessionPreparePrefixCompaction(xllm_session*, bool force, uint64_t budget, xllm_error*);
/* Suppress soft retries on this window. Forced/hard recovery is still allowed. */
XRT_API void xllmCompactionDefer(xllm_compaction*);
XRT_API bool xllmCompactionUsesPrefix(const xllm_compaction*);
XRT_API bool xllmCompactionBuildRequest(const xllm_compaction*, const char* instruction, xllm_request*, xllm_error*);
XRT_API const char* xllmCompactionPrompt(const xllm_compaction* pCompaction);
XRT_API uint64_t xllmCompactionThroughSequence(const xllm_compaction* pCompaction);
XRT_API uint64_t xllmCompactionEstimatedTokens(const xllm_compaction* pCompaction);
/* Project the local suffix, protected user, tools and fixed messages before
 * adding a new summary. UINT64_MAX for custom or reduced-tail fallback plans. */
XRT_API uint64_t xllmCompactionRetainedTokens(const xllm_compaction* pCompaction);
/* Repair missing structural headings without rewriting or dropping any of the
 * candidate's text. Reject empty/short/oversized candidates and reapply the
 * configured evaluator. Caller owns the returned malloc-compatible string. */
XRT_API bool xllmCompactionNormalizeSummary(const xllm_compaction* pCompaction,
    const char* sCandidate, char** psSummary, xllm_error* pError);
/* Record the meta-call usage before committing (exact summary accounting). */
XRT_API bool xllmCompactionSetUsage(xllm_compaction* pCompaction, const xllm_usage* pUsage);
XRT_API bool xllmCompactionEvaluateSummary(const xllm_compaction* pCompaction, const char* sSummary,
    xllm_compaction_quality* pQuality, xllm_error* pError);
/* Stronger policy for automatic checkpoints. Compare both complete
 * windows with the same estimator before the journal is touched. */
XRT_API bool xllmSessionCommitCompactResponse(xllm_session* session, xllm_compaction* plan,
    const xllm_response* response, xllm_error* error);
XRT_API bool xllmSessionCommitCompaction(xllm_session* pSession, xllm_compaction* pCompaction, const char* sSummary, xllm_error* pError);
/* Destroy also aborts an active transaction for source compatibility. */
XRT_API void xllmCompactionDestroy(xllm_compaction* pCompaction);

XRT_API bool xllmSessionSave(const xllm_session* pSession, const char* sPath, xllm_error* pError);
XRT_API xllm_session* xllmSessionLoad(const char* sPath, xllm_error* pError);

#define XLLM_SESSION_RESTORE_ABI_VERSION 1u
typedef struct xllm_session_restore_options {
    uint32_t uSize, uAbiVersion;
    size_t iMaxSnapshotBytes, iMaxJournalBytes, iMaxValues, iMaxRecords;
    uint32_t uMaxDepth, uReserved0;
    uint64_t uDeadline;           /* XRT monotonic deadline; 0 = no deadline */
    const xcancel* pCancel;       /* borrowed only during Restore */
    const xllm_session_config* pConfigIfNew; /* used only with an empty snapshot */
} xllm_session_restore_options;

/* Defaults: snapshot 32 MiB, journal 64 MiB, 262144 values per JSON record,
 * 65536 records and depth 64. Callers may override these finite budgets. */
XRT_API void xllmSessionRestoreOptionsInit(xllm_session_restore_options* pOptions);
/* Synchronous, filesystem-free restoration from borrowed bytes. Uses the same
 * persisted format/legacy defaults and message/compaction/rewrite core as
 * Load/Recover, but rejects a torn journal tail instead of discarding it.
 * Zero snapshot bytes creates from pConfigIfNew (defaults when NULL); zero
 * journal bytes is valid. Nonzero lengths require non-NULL buffers.
 * Success owns every restored string and has no hooks, cancel
 * state, snapshot path or journal attachment; restore does not invoke a model
 * or execute any tool. Storage paths belong to the caller.
 * Failure destroys all partially restored state. Options must have the current
 * Size/ABI and nonzero budgets; depth must be <= 256. NULL selects defaults. Cancellation/deadline
 * checks occur between bounded parsing/copy/replay steps, not inside arbitrary
 * native instructions. Caller input is never repaired or written back. This is
 * model-context restoration, not validation of a product's session sidecars. */
XRT_API xllm_session* xllmSessionRestore(const void* pSnapshot, size_t iSnapshotBytes,
    const void* pJournal, size_t iJournalBytes,
    const xllm_session_restore_options* pOptions, xllm_error* pError);

/*
 * Journaling is single-writer. Enable it only on a new/recovered session.
 * Mutations are appended before they become visible in memory. The configured
 * durability policy defines whether acknowledgement means append completion or
 * an explicit stable-storage flush. A checkpoint atomically writes the full
 * state and then removes covered journal records.
 */
XRT_API bool xllmSessionEnableJournal(xllm_session* pSession, const char* sJournalPath, xllm_error* pError);
/* Explicit stable-storage barrier, useful with DURABILITY_APPEND. */
XRT_API bool xllmSessionFlushJournal(xllm_session* pSession, xllm_error* pError);
XRT_API void xllmSessionDisableJournal(xllm_session* pSession);
XRT_API const char* xllmSessionJournalPath(const xllm_session* pSession);
/* Single writer only. Requires a durable baseline and a flushed journal.
 * The caller must exclude concurrent modification or replacement of both files. */
XRT_API bool xllmSessionCanDeferCheckpoint(const xllm_session* pSession, const char* sSnapshotPath);
XRT_API bool xllmSessionCheckpoint(xllm_session* pSession, const char* sSnapshotPath, xllm_error* pError);
/* Both paths are required and must be non-empty; a snapshot FILE that does
 * not exist yet selects the journal-only replay: the session is created from
 * pConfigIfNew (defaults when NULL) and every entry is replayed from the
 * journal. Recovery always re-attaches the journal for continued append. */
XRT_API xllm_session* xllmSessionRecover(const char* sSnapshotPath, const char* sJournalPath,
    const xllm_session_config* pConfigIfNew, xllm_error* pError);

/* ------------------------------------------------------------------ */
#ifdef __cplusplus
}
#endif

#endif /* selected xllm_session */

#endif
