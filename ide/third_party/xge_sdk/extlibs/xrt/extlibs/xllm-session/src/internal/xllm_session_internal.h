#ifndef XLLM_SESSION_INTERNAL_H
#define XLLM_SESSION_INTERNAL_H

#include <xllm-session.h>

#include "../../../xllm/src/internal/xllm_time.h"
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct xllm_session_entry
{
    uint64_t uSequence;
    uint64_t uTurn;
    uint64_t uIssuedWindow;
    xllm_session_result_ref *pResultRef;
    /* 1-based ledger index. A source links to its latest use, a use to
     * its predecessor. Derived on append, never part of the snapshot ABI. */
    size_t iSourceLink;
    uint64_t uEstimatedTokens;
    uint32_t uFlags;
    xllm_message tMessage;
} xllm_session_entry;

const xllm_session_entry *xllm_session__carried_source(const xllm_session *, const xllm_session_entry *);
uint64_t xllm_session__render_cost(const xllm_session *, const xllm_session_entry *);

typedef struct xllm_session_buf
{
    char *pData;
    size_t iLen;
    size_t iCap;
} xllm_session_buf;
bool xllm_session__append_source(xllm_session_buf *, const xllm_session_entry *);

/* The operation enum is internal in production.  Test builds use it to arm
 * one deterministic storage failure without installing a production-global
 * callback or allocator selector. */
typedef enum xllm_session_test_storage_operation
{
    XLLM_SESSION_TEST_STORAGE_NONE = 0,
    XLLM_SESSION_TEST_STORAGE_STAT,
    XLLM_SESSION_TEST_STORAGE_OPEN,
    XLLM_SESSION_TEST_STORAGE_WRITE,
    XLLM_SESSION_TEST_STORAGE_FLUSH,
    XLLM_SESSION_TEST_STORAGE_CLOSE,
    XLLM_SESSION_TEST_STORAGE_SET_SIZE,
    XLLM_SESSION_TEST_STORAGE_DELETE,
    XLLM_SESSION_TEST_STORAGE_ATOMIC_WRITE,
    XLLM_SESSION_TEST_STORAGE_SNAPSHOT_READ,
    XLLM_SESSION_TEST_STORAGE_JOURNAL_READ
} xllm_session_test_storage_operation;

#if defined(XLLM_SESSION_TEST_FAULTS)
typedef enum xllm_session_test_storage_mode
{
    XLLM_SESSION_TEST_STORAGE_MODE_NONE = 0,
    XLLM_SESSION_TEST_STORAGE_MODE_FAIL,
    XLLM_SESSION_TEST_STORAGE_MODE_SHORT_WRITE
} xllm_session_test_storage_mode;

typedef struct xllm_session_test_storage_fault
{
    xllm_session_test_storage_operation eOperation;
    xllm_session_test_storage_mode eMode;
    size_t iOccurrence;
    size_t iSeen;
} xllm_session_test_storage_fault;

void xllm_session__test_alloc_fail(size_t iAllocation);
void xllm_session__test_alloc_reset(void);
size_t xllm_session__test_alloc_count(void);
void xllm_session__test_storage_fail(xllm_session_test_storage_operation eOperation,
                                     xllm_session_test_storage_mode eMode, size_t iOccurrence);
void xllm_session__test_storage_reset(void);
#endif

struct xllm_session
{
    xllm_session_config tConfig;
    xllm_session_state eState;
    xllm_session_state eCompactionResumeState;
    struct xllm_compaction *pActiveCompaction;
    bool bRestoring;
    bool bAdoptJournalBranch;
    char sBranchId[33];
    xllm_session_entry *pEntries;
    size_t iEntryCount;
    size_t iEntryCap;
    uint64_t uNextSequence;
    uint64_t uCurrentTurn;
    uint64_t uCompactedThrough;
    uint64_t uCompactionCount;
    uint64_t uJournalSequence;
    char *sSummary;
    xllm_message tSummaryMessage; /* committed bridge, including the asset list at commit */
    char *sJournalPath;
    char *sCheckpointPath; /* baseline for this journal */
    uint64_t uJournalBytes;
    char *sStyleStorage; /* owned config strings */
    xllm_error tLastPersistenceError;
    bool bHasLastPersistenceError;
    /* --- asset ledger (survives compaction by design) --- */
    char **psReadFiles;
    uint64_t *puReadFileSequences; /* first note's preceding message seq */
    size_t iReadFileCount;
    size_t iReadFileCap;
    char **psModifiedFiles;
    uint64_t *puModifiedFileSequences;
    size_t iModifiedFileCount;
    size_t iModifiedFileCap;
    /* --- v3 governance (exact feedback loop) --- */
    uint32_t uSummaryGeneration;    /* +1 per compaction */
    uint64_t uSummaryPromptAtBirth; /* meta-call usage, exact */
    uint64_t uSummaryOutputAtBirth;
    bool bFillSeen;       /* any usage feedback ever received */
    bool bFillExactValid; /* current fill_exact usable */
    uint64_t uFillExact;  /* last prompt+output tokens */
    uint64_t uCachedInputTokens;
    bool bCacheReadReported;
    uint64_t uIncrementMax;       /* worst-case next-turn growth envelope */
    uint64_t uFillSequence;       /* last ledger sequence covered by usage */
    uint64_t uProfileFingerprint; /* usage tokenizer/model identity */
    xllm_request_conditions tConditions;
    /* --- performance caches (尾账 #1/#3) ---
     * bStatsDirty: any mutation that stats reads (entries, watermarks,
     * summary, governance fill) sets it; GetStats rebuilds lazily. The
     * const API keeps its promise — the cache is lazy evaluation, not
     * observable state. uRenderGeneration: bumped by the same mutators;
     * wire-prefix caches key on it (owner pointer + generation). */
    bool bStatsDirty;
    xllm_session_stats tStatsCache;
    uint64_t uRenderGeneration;
    /* Only discount the retained portion of an observed prefix. Never call
     * this an exact observation or apply the discount to new input. */
    uint64_t uCalibratedWindow, uRetainedDiscount;
    uint64_t uDeferredWindow;
    bool bDeferredCompaction;
    uint64_t uSessionNonce;     /* global unique-per-instance: prefix-cache
                                 * owner identity survives address reuse */
    xllm_session_pressure eLastPressure;
    /* --- v3 strategy and hooks (borrowed) --- */
    const xllm_compaction_ops *pOps;
    const xllm_session_hooks *pHooks;
    bool bInHook; /* re-entrancy guard for ops/hooks */
};

#define XLLM_SESSION_CHECKPOINT_LABEL "[Responses checkpoint]"

struct xllm_compaction
{
    xllm_session *pSession;
    uint64_t uBaseCompactedThrough;
    uint64_t uThroughSequence;
    uint64_t uEstimatedTokens;
    uint64_t uRetainedTokens;
    uint64_t uUsagePromptTokens; /* meta-call usage recorded by the host */
    uint64_t uUsageOutputTokens;
    char *sPrompt;
    bool bPrefix;
    uint64_t uBaseGeneration;
    uint64_t uBaseNext;
    bool bCommitted;
};

char *xllm_session__strdup(const char *sText);
void *xllm_session__malloc(size_t iSize);
void *xllm_session__calloc(size_t iCount, size_t iSize);
void *xllm_session__realloc(void *pMemory, size_t iSize);
void xllm_session__storage_error(xllm_error *pError, xllm_error_stage eStage,
                                 const char *sOperation, const char *sPath, const char *sFallback);
void xllm_session__storage_error_remember(xllm_session *pSession, xllm_error_stage eStage,
                                          const char *sOperation, const char *sPath,
                                          const char *sFallback);
void xllm_session__storage_error_copy(const xllm_session *pSession, xllm_error *pError,
                                      xllm_error_code eFallbackCode, const char *sFallback);
bool xllm_session__storage_path_info(const char *sPath, bool *pbExists, uint64_t *pSize);
xfile xllm_session__storage_open(const char *sPath, uint32_t uFlags);
bool xllm_session__storage_write_full(xfile File, const void *pData, size_t iSize);
bool xllm_session__storage_flush(xfile File);
bool xllm_session__storage_close(xfile File);
bool xllm_session__storage_set_size(const char *sPath, uint64_t iSize);
bool xllm_session__storage_delete(const char *sPath);
bool xllm_session__storage_atomic_write(const char *sPath, xbytesview tData);
void *xllm_session__storage_read_all(const char *sPath, size_t *pSize,
                                     xllm_session_test_storage_operation eOperation);
bool xllm_session__message_clone(xllm_message *pDst, const xllm_message *pSrc);
bool xllm_session__buf_append(xllm_session_buf *pBuf, const void *pData, size_t iLen);
bool xllm_session__buf_cstr(xllm_session_buf *pBuf, const char *sText);
bool xllm_session__buf_char(xllm_session_buf *pBuf, char ch);
bool xllm_session__buf_u64(xllm_session_buf *pBuf, uint64_t uValue);
bool xllm_session__json_string(xllm_session_buf *pBuf, const char *sText);
char *xllm_session__buf_detach(xllm_session_buf *pBuf);
void xllm_session__buf_unit(xllm_session_buf *pBuf);
void xllm_session__error(xllm_error *pError, xllm_error_code eCode, const char *sMessage);
bool xllm_session__state_is_compaction(xllm_session_state eState);
bool xllm_session__state_is_stable(xllm_session_state eState);
bool xllm_session__rewrite_boundary_valid(const xllm_session *pSession, uint64_t uThroughSequence);
void xllm_session__truncate_apply(xllm_session *pSession, uint64_t uThroughSequence, bool bClear);
bool xllm_session__state_require(xllm_session *pSession, xllm_session_state eExpected,
                                 xllm_error *pError, const char *sOperation);
void xllm_session__state_set(xllm_session *pSession, xllm_session_state eState);
bool xllm_session__append_message(xllm_session *pSession, uint64_t uTurn,
                                   const xllm_message *pMessage, uint32_t uFlags,
                                   size_t iFirstPairCandidate, bool bUpdateState,
                                   const xllm_usage *pUsage,
                                   const xllm_session_result_ref *pResultRef);
bool xllm_session__load_reference(xvalue *Entry, xllm_session_result_ref *Ref);
size_t xllm_session__reference_index(const xllm_session *Session, uint64_t Sequence);
void xllm_session__finish_snapshot_entries(xllm_session *pSession);
uint64_t xllm_session__input_budget(const xllm_session *pSession);
bool xllm_session__entry_is_active(const xllm_session *pSession, const xllm_session_entry *pEntry);
uint64_t xllm_session__prefix_stamp(const xllm_session *);
const xllm_session_entry *xllm_session__latest_user(const xllm_session *);
const xllm_session_entry *xllm_session__latest_pinned_system(const xllm_session *pSession);
bool xllm_session__entry_is_rendered(const xllm_session *pSession,
                                    const xllm_session_entry *pEntry,
                                    const xllm_session_entry *pLatestSystem);
uint32_t xllm_session__pending_tool_calls(const xllm_session *pSession);
bool xllm_session__journal_append_turn(xllm_session *pSession, uint64_t uTurn);
bool xllm_session__journal_append_entry(xllm_session *pSession, const xllm_session_entry *pEntry,
                                        const xllm_usage *pUsage);
bool xllm_session__journal_append_usage(xllm_session *pSession, const xllm_usage *pUsage);
bool xllm_session__journal_append_conditions(xllm_session *Session,
                                              const xllm_request_conditions *Conditions);
void xllm_session__apply_conditions(xllm_session *Session,
                                     const xllm_request_conditions *Conditions);
bool xllm_session__journal_append_profile(xllm_session *pSession, uint64_t uProfile);
void xllm_session__apply_profile_id(xllm_session *pSession, uint64_t uProfile);
uint64_t xllm_session__usage_fill(const xllm_usage *pUsage);
bool xllm_session__usage_cached(const xllm_usage *pUsage);
void xllm_session__apply_usage(xllm_session *pSession, const xllm_usage *pUsage);
bool xllm_session__restore_usage(xllm_session *pSession, xvalue *pUsage);
bool xllm_session__journal_append_compaction(xllm_session *pSession, uint64_t uThroughSequence,
                                             uint32_t uGeneration, uint64_t uPromptTokens,
                                             uint64_t uOutputTokens, const char *sSummary, const char *checkpoint);
bool xllm_session__journal_append_rewrite(xllm_session *pSession, const char *sOperation,
                                          uint64_t uThroughSequence,
                                          uint64_t uPreviousNextSequence);
bool xllm_session__write_entry(xllm_session_buf *pJson, const xllm_session_entry *pEntry);
bool xllm_session__checksum_append(xllm_session_buf *pJson);
bool xllm_session__checksum_verify(const char *pData, size_t iLen);
bool xllm_session__checksum_restore(const char *pData, size_t iLen,
                                    const xllm_session_restore_options *pOptions,
                                    xllm_error *pError);
xvalue *xllm_session__json_get(xvalue *pObject, const char *sKey);
const char *xllm_session__json_text(xvalue *pObject, const char *sKey);
bool xllm_session__json_uint(xvalue* pObject, const char* sKey, uint64_t* puValue);
bool xllm_session__load_branch(xllm_session *session, xvalue *root, bool adopt);
/* Only known keys may enter a versioned persistence record. Both lists are NULL-terminated. */
bool xllm_session__only_keys(xvalue *object, const char *const *common, const char *const *fields);
bool xllm_session__json_uint_valid(xvalue* pObject, const char* sKey, uint64_t uMax, bool bRequired);
uint64_t xllm_session__json_u64(xvalue *pObject, const char *sKey, uint64_t uDefault);
double xllm_session__json_double(xvalue *pObject, const char *sKey, double fDefault);
bool xllm_session__write_parts(xllm_session_buf *pJson, const xllm_message *pMessage);
bool xllm_session__load_parts(xllm_message *pMessage, xvalue *pEntry,
                              const xllm_session_restore_options *pOptions, xllm_error *pError);
bool xllm_session__load_message(xllm_message *pMessage, xvalue *pEntry,
                                const xllm_session_restore_options *pOptions, xllm_error *pError);
bool xllm_session__restore_check(const xllm_session_restore_options *pOptions, xllm_error *pError);
bool xllm_session__restore_strings(const xvalue *pValue,
                                   const xllm_session_restore_options *pOptions,
                                   xllm_error *pError);
xllm_session *xllm_session__load_snapshot(const char *pData, size_t iBytes,
                                          const xllm_session_restore_options *pOptions,
                                          xllm_error *pError);

/* governance (govern.c) */
uint64_t xllm_session__usage_growth(const xllm_session *pSession);
uint64_t xllm_session__profile_fingerprint(const xllm_model_profile *pProfile);
void xllm_session__invalidate_fill(xllm_session *pSession);
xllm_session_pressure xllm_session__pressure_exact(const xllm_session *pSession);
void xllm_session__event(xllm_session *pSession, xllm_session_event_type eType, uint64_t uSeqFrom,
                         uint64_t uSeqTo, const char *sText);
void xllm_session__pressure_event(xllm_session *pSession);
bool xllm_session__hook_enter(xllm_session *pSession, xllm_error *pError, const char *sStage);
void xllm_session__hook_leave(xllm_session *pSession);

/* compaction pipeline (compact.c) */
typedef struct
{
    uint32_t uFlag;
    const char *sHeading;
} xllm_session_section;
typedef struct
{
    const char *sId;
    const char *sInstruction;
    const xllm_session_section *pSections;
    size_t iSectionCount;
} xllm_session_style;
const xllm_session_style *xllm_session__style(const xllm_session *pSession);
bool xllm_session__summary_text_ok(const xllm_session *pSession, const char *sSummary);
uint64_t xllm_session__tail_cut(const xllm_session *pSession, uint64_t uKeepTokens,
                                uint64_t uFloor /* exclusive lower bound */);
char *xllm_session__serialize_candidates(const xllm_session *pSession, uint64_t uFrom,
                                         uint64_t uTo);
bool xllm_session__turn_is_safe(const xllm_session *pSession, uint64_t uTurn);
bool xllm_session__plan_pair_safe(const xllm_session *pSession, uint64_t uThrough);

/* render (render.c) */
bool xllm_session__freeze_summary(const xllm_session *session, const char *summary,
                                   uint64_t through, const char *assets, const char *checkpoint, xllm_message *message);
const char *xllm_session__summary_assets(const xllm_session *session);

/* asset ledger (core.c) */
bool xllm_session__note_file(char ***ppsList, uint64_t **ppuSequences, size_t *piCount,
                             size_t *piCap, const char *sPath, uint64_t uAfterSequence,
                             bool *pbAdded);
bool xllm_session__append_ledger_blocks(xllm_session_buf *pBuf, const xllm_session *pSession);
bool xllm_session__journal_append_ledger(xllm_session *pSession, const char *sKind,
                                         const char *sPath);

#endif
