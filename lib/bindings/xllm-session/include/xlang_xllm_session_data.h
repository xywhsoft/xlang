#ifndef XLANG_XLLM_SESSION_DATA_H
#define XLANG_XLLM_SESSION_DATA_H

#include "xlang_xllm_session.h"
#include "xlang_xllm_data.h"
#include <__xl_runtime/xl6_foreign_view.h>
#include <string.h>

extern const XL6_ForeignViewDescriptorV1 xl6ResultRefPolicy;
int xl6ResultRefOpen(size_t assets, size_t deliveries, xllm_session_result_ref** output);
void xl6ResultRefDrop(xllm_session_result_ref* value);
void xl6ResultRefClear(xllm_session_result_ref* value);
bool xl6ResultRefSource(xllm_session_result_ref* value, xstrview id, uint64_t start, uint64_t length);
bool xl6ResultRefLink(xllm_session_result_ref* value, xstrview id, uint64_t sequence);
bool xl6ResultRefAsset(xllm_session_result_ref* value, xstrview key, xstrview hash, uint64_t bytes);
bool xl6SessionAddReferenceAsset(xllm_session* session, uint64_t turn, const char* source,
                                 const char* text, xstrview key, xstrview hash, uint64_t bytes);
bool xl6ResultRefDelivery(xllm_session_result_ref* value, xstrview id, uint64_t task, bool issued);

extern const XL6_ForeignViewDescriptorV1 xl6SessionPolicy;

extern const XL6_ForeignViewDescriptorV1 xl6SnapshotPolicy;
int xl6SnapshotCopyConfig(const xllm_session_snapshot*, xllm_session_config*, bool*);
extern const XL6_ForeignViewDescriptorV1 xl6SessionConfigPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6SessionBudgetPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6SessionStatsPolicy;

extern const XL6_ForeignViewDescriptorV1 xl6SessionRestoreOptionsPolicy;
static inline void xl6SessionRestoreOptionsRollback(xllm_session_restore_options* value) { (void)value; }

/* XRT file and parser diagnostics are secondary to the provider result.
 * After a failed call with a populated xllm_error, keep that full record
 * and the native status instead of raising from the thread's error slot. */
static inline bool xl6SessionStorageResult(bool ok, const xllm_error* issue)
{
    if (!ok && issue && issue->eCode != XLLM_ERROR_NONE && xrtGetError()) xrtClearError();
    return ok;
}

static inline bool xl6SessionSave(const xllm_session* session, const char* path, xllm_error* issue)
{
    return xl6SessionStorageResult(xllmSessionSave(session, path, issue), issue);
}

static inline bool xl6SessionCheckpoint(xllm_session* session, const char* path, xllm_error* issue)
{
    return xl6SessionStorageResult(xllmSessionCheckpoint(session, path, issue), issue);
}

static inline bool xl6SessionFlushJournal(xllm_session* session, xllm_error* issue)
{
    return xl6SessionStorageResult(xllmSessionFlushJournal(session, issue), issue);
}

static inline bool xl6SessionEnableJournal(xllm_session* session, const char* path, xllm_error* issue)
{
    return xl6SessionStorageResult(xllmSessionEnableJournal(session, path, issue), issue);
}

static inline int xl6SessionLoad(const char* filename, xllm_error* issue, xllm_session** output)
{
    *output = xllmSessionLoad(filename, issue);
    xl6SessionStorageResult(*output != NULL, issue);
    return 0;
}

static inline int xl6SessionRecover(const char* snapshot, const char* journal, xllm_error* issue,
                                    const xllm_session_config* initial, xllm_session** output)
{
    *output = xllmSessionRecover(snapshot, journal, initial, issue);
    xl6SessionStorageResult(*output != NULL, issue);
    return 0;
}

#define xl6SessionRestoreDefault xl6SessionRestore
int xl6SessionRestore(const void* snapshot, size_t snapshotSize, const void* journal, size_t journalSize,
                      xllm_error* issue, xvalue* token, const xllm_session_restore_options* options,
                      const xllm_session_config* initial, xllm_session** output);

/* Journal writes can fail through a mutator with no diagnostic argument.
 * Keep the native zero/false result only for a recorded storage error. */
void xl6SessionMatchJournalError(const xllm_session* session, const xerror* error);
#define XL6_SESSION_JOURNALED(type, name, parameters, arguments)              \
    static inline type xl6Session##name parameters                           \
    {                                                                        \
        type result = xllmSession##name arguments;                           \
        if (!result) {                                                       \
            const xerror* error = xrtGetError();                             \
            if (error) xl6SessionMatchJournalError(session, error);           \
        }                                                                    \
        return result;                                                       \
    }

XL6_SESSION_JOURNALED(uint64_t, BeginTurn,
    (xllm_session* session),
    (session))
XL6_SESSION_JOURNALED(bool, AddText,
    (xllm_session* session, uint64_t uTurn, xllm_role eRole, const char* sContent, uint32_t uFlags),
    (session, uTurn, eRole, sContent, uFlags))
XL6_SESSION_JOURNALED(bool, AddMessage,
    (xllm_session* session, uint64_t uTurn, const xllm_message* pMessage, uint32_t uFlags),
    (session, uTurn, pMessage, uFlags))
XL6_SESSION_JOURNALED(bool, AddAssistantResponse,
    (xllm_session* session, uint64_t uTurn, const xllm_response* pResponse),
    (session, uTurn, pResponse))
XL6_SESSION_JOURNALED(bool, AddToolResult,
    (xllm_session* session, uint64_t uTurn, const char* sToolCallId, const char* sContent, const xllm_session_result_ref* ref),
    (session, uTurn, sToolCallId, sContent, ref))
XL6_SESSION_JOURNALED(bool, AddToolResultWithImage,
    (xllm_session* session, uint64_t uTurn, const char* sToolCallId, const char* sContent,
    const unsigned char* pImageBytes, size_t iImageSize, const char* sImageMime, const xllm_session_result_ref* ref),
    (session, uTurn, sToolCallId, sContent, pImageBytes, iImageSize, sImageMime, ref))
XL6_SESSION_JOURNALED(bool, AddReference,
    (xllm_session* session, uint64_t uTurn, const char* sSource, const char* sContent, const xllm_session_result_ref* ref),
    (session, uTurn, sSource, sContent, ref))
XL6_SESSION_JOURNALED(bool, RecordUsage,
    (xllm_session* session, const xllm_usage* pUsage),
    (session, pUsage))
XL6_SESSION_JOURNALED(bool, NoteFileRead,
    (xllm_session* session, const char* sPath),
    (session, sPath))
XL6_SESSION_JOURNALED(bool, NoteFileModified,
    (xllm_session* session, const char* sPath),
    (session, sPath))
XL6_SESSION_JOURNALED(bool, SetSystemPrompt,
    (xllm_session* session, const char* sText, xllm_error* pError),
    (session, sText, pError))
XL6_SESSION_JOURNALED(bool, TruncateAfter,
    (xllm_session* session, uint64_t uThroughSequence, xllm_error* pError),
    (session, uThroughSequence, pError))
XL6_SESSION_JOURNALED(bool, Clear,
    (xllm_session* session, xllm_error* pError),
    (session, pError))

#undef XL6_SESSION_JOURNALED

/* Fresh in-place records contain no owned strings. */
static inline void xl6SessionConfigRollback(xllm_session_config* value) { (void)value; }
static inline void xl6SessionBudgetRollback(xllm_session_budget* value) { (void)value; }
static inline void xl6SessionStatsRollback(xllm_session_stats* value) { (void)value; }
static inline void xl6SessionStatsInit(xllm_session_stats* value) { memset(value, 0, sizeof(*value)); }

bool xl6SessionStyleCopy(xllm_session_config*, xstrview);
void xl6SessionClearStyle(xllm_session_config*);
bool xl6SessionConfigFromProfile(xllm_session_config*, const xllm_model_profile*, xllm_error*);
int xl6SessionCopyConfig(const xllm_session*, xllm_session_config*, bool*);

/* ConfigInit overwrites all fields. Release the binding-owned string first. */
static inline void xl6SessionConfigReset(xllm_session_config* config)
{
    xl6SessionClearStyle(config);
    xllmSessionConfigInit(config);
}

static inline int xl6SessionOpen(xllm_error* error, const xllm_session_config* config, xllm_session** output)
{
    *output = xllmSessionCreate(config, error);
    return 0;
}

static inline int xl6SessionOpenForProfile(const xllm_model_profile* profile, xllm_error* error,
                                           const xllm_session_config* overrides, xllm_session** output)
{
    *output = xllmSessionCreateForProfile(overrides, profile, error);
    return 0;
}

static inline bool xl6SessionApplyProfile(xllm_session* session, const xllm_model_profile* profile,
                                          xllm_error* error, const xllm_session_config* overrides)
{
    return xllmSessionApplyProfile(session, overrides, profile, error);
}

#define xl6SessionConfigFromBuiltin xl6SessionConfigFromProfile
#define xl6SessionOpenForBuiltin xl6SessionOpenForProfile
#define xl6SessionApplyBuiltin xl6SessionApplyProfile

typedef struct XL6SessionCallbacks {
    xllm_session_hooks hooks;
    XL6SessionCallbackOwner owner;
    size_t writers;
} XL6SessionCallbacks;

/* Only binding-created, single-writer sessions reach these helpers.
 * The immutable hook table is the first member of the retained record. */
bool xl6SessionCanClose(void* raw);
bool xl6CompactionCanCall(void* raw);
static inline XL6SessionCallbacks* xl6SessionCallbacksOf(const xllm_session* writer)
{
    return (XL6SessionCallbacks*)xl6SessionNativeHooks(writer);
}

bool xl6SessionSetHooks(xllm_session* writer, const xllm_session_hooks* hooks, const XL6SessionCallbackOwner* owner);
void xl6SessionDropHooks(XL6SessionCallbacks* slot);

typedef struct XL6SessionStrategy {
    XL6SessionOps ops;
    XL6SessionCallbackOwner owner;
    size_t writers;
} XL6SessionStrategy;

static inline XL6SessionStrategy* xl6SessionStrategyOf(const xllm_session* writer)
{
    return (XL6SessionStrategy*)xl6SessionNativeOps(writer);
}

bool xl6SessionSetStrategy(xllm_session* writer, const xllm_compaction_ops* ops, const XL6SessionCallbackOwner* owner);
void xl6SessionDropStrategy(XL6SessionStrategy* slot);

static inline bool xl6SessionEventStats(const xllm_session_event* event, xllm_session_stats* output)
{
    if (!event->pStats) return false;
    *output = *event->pStats;
    return true;
}

static inline void xl6SessionRelease(xllm_session* writer)
{
    XL6SessionCallbacks* slot = xl6SessionCallbacksOf(writer);
    XL6SessionStrategy* strategy = xl6SessionStrategyOf(writer);
    xllmSessionDestroy(writer);
    if (strategy) xl6SessionDropStrategy(strategy);
    if (slot) xl6SessionDropHooks(slot);
}

/* ForkAt copies the borrowed pointers, then emits SESSION_FORKED on
 * the child before returning. Its callback may rebind the parent. */
typedef struct XL6SessionForkRefs {
    XL6SessionCallbacks* callbacks;
    XL6SessionStrategy* strategy;
} XL6SessionForkRefs;

static inline bool xl6SessionPrepareFork(const xllm_session* source, XL6SessionForkRefs* held)
{
    XL6SessionCallbacks* slot = xl6SessionCallbacksOf(source);
    XL6SessionStrategy* strategy = xl6SessionStrategyOf(source);
    if ((slot && slot->writers == SIZE_MAX) || (strategy && strategy->writers == SIZE_MAX)) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    if (slot) {
        if (!slot->owner.Hold(slot->owner.reference.Data)) return false;
        ++slot->writers;
    }
    if (strategy) {
        if (!strategy->owner.Hold(strategy->owner.reference.Data)) {
            if (slot) xl6SessionDropHooks(slot);
            return false;
        }
        ++strategy->writers;
    }
    *held = (XL6SessionForkRefs){slot, strategy};
    return true;
}

static inline int xl6SessionKeepFork(xllm_session* forked, XL6SessionForkRefs held, xllm_session** output)
{
    if (!forked) {
        if (held.strategy) xl6SessionDropStrategy(held.strategy);
        if (held.callbacks) xl6SessionDropHooks(held.callbacks);
    }
    *output = forked;
    return 0;
}

static inline int xl6SessionFork(const xllm_session* session, xllm_error* issue, xllm_session** output)
{
    XL6SessionForkRefs held;
    *output = NULL;
    if (!xl6SessionPrepareFork(session, &held)) return -1;
    return xl6SessionKeepFork(xllmSessionFork(session, issue), held, output);
}

static inline int xl6SessionForkAt(const xllm_session* session, uint64_t through, xllm_error* issue, xllm_session** output)
{
    XL6SessionForkRefs held;
    *output = NULL;
    if (!xl6SessionPrepareFork(session, &held)) return -1;
    return xl6SessionKeepFork(xllmSessionForkAt(session, through, issue), held, output);
}

static inline int xl6SessionTail(const xllm_session* session, xllm_session_tail* output)
{
    return xllmSessionGetTail(session, output);
}

/* Project each borrowed field in one admitted call. No entry or child
 * pointer survives a subsequent mutation. Reuse the model's child readers. */

static inline bool xl6SessionEntry(const xllm_session* session, size_t index,
                                   xllm_session_entry_view* entry, bool required)
{
    entry->iSize = sizeof(*entry);
    if (xllmSessionEntryAt(session, index, entry)) return true;
    if (required) xrtSetErrorKind(index < xllmSessionEntryCount(session) ? XERR_STATE : XERR_RANGE);
    return false;
}

static inline bool xl6SessionHasEntry(const xllm_session* session, size_t index)
{
    xllm_session_entry_view entry;
    return xl6SessionEntry(session, index, &entry, false);
}

#define XL6_SESSION_ENTRY(name, member, type)                                           \
    static inline int name(const xllm_session* session, size_t index, type* output)     \
    {                                                                                  \
        xllm_session_entry_view entry;                                                 \
        if (!xl6SessionEntry(session, index, &entry, true)) return 0;                  \
        *output = entry.member;                                                        \
        return 1;                                                                      \
    }

XL6_SESSION_ENTRY(xl6SessionSequenceAt, uSequence, uint64_t)
XL6_SESSION_ENTRY(xl6SessionTurnAt, uTurn, uint64_t)
XL6_SESSION_ENTRY(xl6SessionFlagsAt, uFlags, unsigned int)
XL6_SESSION_ENTRY(xl6SessionEntryActiveAt, bActive, bool)
XL6_SESSION_ENTRY(xl6SessionEntryRoleAt, pMessage->eRole, unsigned int)
XL6_SESSION_ENTRY(xl6SessionEntryContentAt, pMessage->sContent, const char*)
XL6_SESSION_ENTRY(xl6SessionEntryReasoningAt, pMessage->sReasoningContent, const char*)
XL6_SESSION_ENTRY(xl6SessionEntryToolCallIdAt, pMessage->sToolCallId, const char*)
XL6_SESSION_ENTRY(xl6SessionEntryNativeJsonAt, pMessage->sNative, const char*)
XL6_SESSION_ENTRY(xl6SessionEntryPartCountAt, pMessage->iPartCount, size_t)
XL6_SESSION_ENTRY(xl6SessionEntryToolCallCountAt, pMessage->iToolCallCount, size_t)
XL6_SESSION_ENTRY(xl6SessionEntryPartCapacityAt, pMessage->iPartCap, size_t)
XL6_SESSION_ENTRY(xl6SessionEntryToolCallCapacityAt, pMessage->iToolCallCap, size_t)

XL6_SESSION_ENTRY(xl6SessionHasResultRefAt, pResultRef != NULL, bool)
#undef XL6_SESSION_ENTRY

#define XL6_SESSION_CHILD(name, read, type)                                      \
    static inline int name(const xllm_session* session, size_t index, size_t child,   \
                           type* output)                                             \
    {                                                                                \
        xllm_session_entry_view entry;                                               \
        return xl6SessionEntry(session, index, &entry, true) &&                       \
               read(entry.pMessage, child, output);                                   \
    }

XL6_SESSION_CHILD(xl6SessionEntryPartKindAt, xl6XllmPartKindAt, unsigned int)
XL6_SESSION_CHILD(xl6SessionEntryPartDataAt, xl6XllmPartDataAt, xbytesview)
XL6_SESSION_CHILD(xl6SessionEntryPartTextAt, xl6XllmPartTextAt, const char*)
XL6_SESSION_CHILD(xl6SessionEntryPartNativeTypeAt, xl6XllmPartNativeTypeAt, const char*)
XL6_SESSION_CHILD(xl6SessionEntryPartMediaTypeAt, xl6XllmPartMediaTypeAt, const char*)
XL6_SESSION_CHILD(xl6SessionEntryPartSourceUrlAt, xl6XllmPartSourceUrlAt, const char*)
XL6_SESSION_CHILD(xl6SessionEntryPartDetailAt, xl6XllmPartDetailAt, const char*)
XL6_SESSION_CHILD(xl6SessionEntryToolIdAt, xl6XllmToolIdAt, const char*)
XL6_SESSION_CHILD(xl6SessionEntryToolNameAt, xl6XllmToolNameAt, const char*)
XL6_SESSION_CHILD(xl6SessionEntryToolArgumentsAt, xl6XllmToolArgumentsAt, const char*)

#undef XL6_SESSION_CHILD

/* Project a single scalar or copied string during the admitted read.
 * Neither the borrowed reference nor a child pointer escapes the call. */
static inline const xllm_session_result_ref* xl6ResultRefAt(const xllm_session* session, size_t index)
{
    xllm_session_entry_view entry;
    if (!xl6SessionEntry(session, index, &entry, true)) return NULL;
    if (!entry.pResultRef) xrtSetErrorKind(XERR_STATE);
    return entry.pResultRef;
}

#define XL6_SESSION_RESULT(name, member, type)                                                       \
    static inline int xl6Session##name##At(const xllm_session* session, size_t index,                \
                                            type* output)                                            \
    {                                                                                                \
        const xllm_session_result_ref* ref = xl6ResultRefAt(session, index);                         \
        if (!ref) return 0;                                                                          \
        *output = ref->member;                                                                       \
        return 1;                                                                                    \
    }

XL6_SESSION_RESULT(ResultSourceId, sSourceId, const char*)
XL6_SESSION_RESULT(ResultBaseSequence, uBaseSequence, uint64_t)
XL6_SESSION_RESULT(ResultBodyStart, uBodyStart, uint64_t)
XL6_SESSION_RESULT(ResultBodyBytes, uBodyBytes, uint64_t)
XL6_SESSION_RESULT(ResultAssetCount, iAssetCount, size_t)
XL6_SESSION_RESULT(ResultDeliveryCount, iDeliveryCount, size_t)

#undef XL6_SESSION_RESULT

#define XL6_SESSION_ITEM(name, member, type, group, array)                                                  \
    static inline int xl6Session##name##At(const xllm_session* session, size_t index,                \
                                            size_t child, type* output)                              \
    {                                                                                                \
        const xllm_session_result_ref* ref = xl6ResultRefAt(session, index);                         \
        if (!ref || !xl6XllmIndex(child, ref->i##group##Count)) return 0;                            \
        *output = ref->array[child].member;                                                          \
        return 1;                                                                                    \
    }

XL6_SESSION_ITEM(ResultAssetKey, sKey, const char*, Asset, pAssets)
XL6_SESSION_ITEM(ResultAssetHash, sSha256, const char*, Asset, pAssets)
XL6_SESSION_ITEM(ResultAssetBytes, uBytes, uint64_t, Asset, pAssets)
XL6_SESSION_ITEM(ResultDeliveryId, sId, const char*, Delivery, pDeliveries)
XL6_SESSION_ITEM(ResultDeliveryTask, uTaskId, uint64_t, Delivery, pDeliveries)
XL6_SESSION_ITEM(ResultDeliveryIssued, bIssued, bool, Delivery, pDeliveries)

#undef XL6_SESSION_ITEM

static inline int xl6SnapshotCreate(const xllm_session* session, xllm_error* issue, xllm_session_snapshot** output)
{
    *output = xllmSessionSnapshotCreate(session, issue);
    return 0;
}

static inline int xl6SnapshotRetain(xllm_session_snapshot* snapshot, xllm_session_snapshot** output)
{
    *output = xllmSessionSnapshotRetain(snapshot);
    return 0;
}

static inline int xl6SnapshotTail(const xllm_session_snapshot* snapshot, xllm_session_tail* output)
{
    return xllmSessionSnapshotGetTail(snapshot, output);
}

/* Normal appends leave the render generation stable for prefix caching.
 * Track entry count separately to expire same-turn borrows as well. */
const uint64_t* xl6SessionRenderGeneration(const xllm_session*, const uint64_t**, const size_t**);

static inline int xl6SessionBuildRequestView(XL6_ForeignView* writer, xllm_request* request,
                                              xllm_error* issue, bool* built)
{
    XL6_ForeignViewCallV1 call = {0};
    *built = false;
    uint8_t writerScope = 0;
    if (!xl6ForeignViewCallBeginV1(writer, &call, &writerScope, sizeof(writerScope))) return 0;
    const xllm_session* session = call.raw;
    /* ABI 7 rejects a nonempty request without borrowing anything. Let the
     * provider set the exact diagnostic before reserving a loan. */
    if (request->iMessageCount) {
        *built = xllmSessionBuildRequestView(session, request, issue);
        return xl6ForeignViewCallEndV1(&call);
    }
    const uint64_t* turn = NULL;
    const size_t* entries = NULL;
    const uint64_t* generation = xl6SessionRenderGeneration(session, &turn, &entries);
    XL6XllmRequestLoan* added = NULL;
    bool ok = xl6XllmRequestAttachLoan(request, writer, generation, turn, entries, &added);
    if (ok) {
        size_t before = request->iMessageCount;
        *built = xllmSessionBuildRequestView(session, request, issue);
        /* A failed render can still append a borrowed prefix. */
        if (added && request->iMessageCount == before && request->pStablePrefixOwner != session)
            ok = xl6XllmRequestDropLoan(request, added);
    }
    return xl6ForeignViewCallEndV1(&call) && ok;
}

/* The request policy has already validated all loans. Only the view
 * receiving the new stamp remains valid when the generation changes. */
static inline bool xl6SessionBindRequest(xllm_session* writer, xllm_request* request,
                                         const xllm_request_conditions* conditions, xllm_error* issue)
{
    if (!xllmSessionBindRequest(writer, request, conditions, issue)) return false;
    const uint64_t* turn;
    const size_t* entries;
    const uint64_t* generation = xl6SessionRenderGeneration(writer, &turn, &entries);
    xl6XllmRequestRefreshLoan(request, generation);
    return true;
}

/* Native success replaces the initialized request in place. Native failure
 * leaves all existing borrows intact. A token is also a traced XRT edge. */
static inline int xl6SnapshotBuildRequest(const xllm_session_snapshot* snapshot, xllm_request* target,
                                          xllm_error* issue, bool* built)
{
    xcancel* previous = target->pCancel;
    const xllm_hooks* hooks = target->pHooks;
    bool borrowed = target->pbMessageBorrowed || target->pbToolBorrowed;
    xrtownershipscope mutation = {0};
    bool loans = xl6XllmRequestHasLoans(target);
    bool traced = previous || loans || hooks;
    if (traced && !xrtOwnershipMutationBegin(&mutation)) return 0;
    *built = xllmSessionSnapshotBuildRequest(snapshot, target, issue);
    if (*built && previous) xrtCancelDestroy(previous);
    if (*built && loans) xl6XllmRequestDropLoans(target);
    bool ended = !traced || xrtOwnershipScopeEnd(&mutation);
    if (*built && hooks) xl6XllmReleaseHooks(hooks);
    if (*built && borrowed) xl6XllmRequestDropLenders(target);
    return ended;
}

#define XL6_SESSION_FILE(prefix, owner, api, kind, count, paths)                                    \
    static inline size_t prefix##kind##FileCount(const owner* session)                              \
    {                                                                                               \
        xllm_file_ledger ledger;                                                                    \
        return api##GetFileLedger(session, &ledger) ? ledger.count : 0;                             \
    }                                                                                               \
    static inline int prefix##kind##FileAt(const owner* session, size_t index, const char** output) \
    {                                                                                               \
        xllm_file_ledger ledger;                                                                    \
        if (!api##GetFileLedger(session, &ledger) || !xl6XllmIndex(index, ledger.count)) return 0;  \
        *output = ledger.paths[index];                                                              \
        return 1;                                                                                   \
    }

static inline bool xl6SessionFindPendingToolCall(const xllm_session* session, uint64_t turn, const char* id)
{
    xllm_pending_tool_call call;
    return xllmSessionFindPendingToolCall(session, turn, id, &call);
}

#define XL6_SESSION_PENDING(prefix, owner, api, name, member, type)                                 \
    static inline int prefix##name(const owner* session, size_t index, type* output)                \
    {                                                                                               \
        xllm_pending_tool_call call;                                                                \
        if (!api##PendingToolCallAt(session, index, &call)) {                                       \
            xrtSetErrorKind(XERR_RANGE);                                                            \
            return 0;                                                                               \
        }                                                                                           \
        *output = call.member;                                                                      \
        return 1;                                                                                   \
    }

#define XL6_SESSION_SUMMARY(prefix, owner, api, name, member, type)                                 \
    static inline type prefix##name(const owner* session)                                           \
    {                                                                                               \
        xllm_session_summary summary;                                                               \
        return api##GetSummary(session, &summary) ? summary.member : 0;                             \
    }

#define XL6_SESSION_READERS(prefix, owner, api)                                                     \
    static inline bool prefix##HasPending(const owner* session, size_t index)                       \
    {                                                                                               \
        xllm_pending_tool_call call;                                                                \
        return api##PendingToolCallAt(session, index, &call);                                       \
    }                                                                                               \
    XL6_SESSION_FILE(prefix, owner, api, Read, iReadFileCount, psReadFiles)                         \
    XL6_SESSION_FILE(prefix, owner, api, Modified, iModifiedFileCount, psModifiedFiles)             \
    XL6_SESSION_PENDING(prefix, owner, api, PendingTurnAt, uTurn, uint64_t)                         \
    XL6_SESSION_PENDING(prefix, owner, api, PendingWindowAt, uIssuedWindow, uint64_t)               \
    XL6_SESSION_PENDING(prefix, owner, api, PendingIdAt, sId, const char*)                          \
    XL6_SESSION_PENDING(prefix, owner, api, PendingNameAt, sName, const char*)                      \
    XL6_SESSION_PENDING(prefix, owner, api, PendingArgumentsAt, sArgumentsJson, const char*)        \
    XL6_SESSION_SUMMARY(prefix, owner, api, SummaryText, sText, const char*)                        \
    XL6_SESSION_SUMMARY(prefix, owner, api, SummaryThrough, uThroughSequence, uint64_t)             \
    XL6_SESSION_SUMMARY(prefix, owner, api, SummaryGeneration, uGeneration, unsigned int)           \
    XL6_SESSION_SUMMARY(prefix, owner, api, SummaryPrompt, uPromptTokensAtBirth, uint64_t)          \
    XL6_SESSION_SUMMARY(prefix, owner, api, SummaryOutput, uOutputTokensAtBirth, uint64_t)

XL6_SESSION_READERS(xl6Session, xllm_session, xllmSession)
XL6_SESSION_READERS(xl6Snapshot, xllm_session_snapshot, xllmSessionSnapshot)

#undef XL6_SESSION_READERS
#undef XL6_SESSION_SUMMARY
#undef XL6_SESSION_PENDING
#undef XL6_SESSION_FILE

extern const XL6_ForeignViewDescriptorV1 xl6CompactionPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6NormalizedSummaryPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6CompactionQualityPolicy;

void xl6SessionFreeSummary(char* summary);
void xl6SessionDestroyCompaction(xllm_compaction* txn);
static inline const char* xl6NormalizedText(const char* summary) { return summary; }
static inline void xl6CompactionQualityRollback(xllm_compaction_quality* value) { (void)value; }
static inline void xl6CompactionQualityInit(xllm_compaction_quality* value) { memset(value, 0, sizeof(*value)); }

static inline int xl6PrepareCompaction(xllm_session* session, bool force, xllm_error* issue,
                                       xllm_compaction** output)
{
    *output = xllmSessionPrepareCompaction(session, force, issue);
    return 0;
}

static inline int xl6PrepareCompactionWithBudget(xllm_session* session, bool force, uint64_t budget,
                                                 xllm_error* issue, xllm_compaction** output)
{
    *output = xllmSessionPrepareCompactionWithBudget(session, force, budget, issue);
    return 0;
}

static inline int xl6PreparePrefixCompaction(xllm_session* session, bool force, uint64_t budget,
                                                 xllm_error* issue, xllm_compaction** output)
{
    *output = xllmSessionPreparePrefixCompaction(session, force, budget, issue);
    return 0;
}

/* False includes the already-valid case. The upstream output is NULL then. */
static inline int xl6NormalizeSummary(const xllm_compaction* txn, const char* candidate,
                                      xllm_error* issue, char** output)
{
    xllmCompactionNormalizeSummary(txn, candidate, output, issue);
    return 0;
}

static inline bool xl6CommitCompaction(xllm_session* session, xllm_compaction* txn,
                                       const char* summary, xllm_error* issue)
{
    return xl6SessionStorageResult(xllmSessionCommitCompaction(session, txn, summary, issue), issue);
}

static inline bool xl6CommitCompactResponse(xllm_session* session, xllm_compaction* txn,
                                       const xllm_response* response, xllm_error* issue)
{
    return xl6SessionStorageResult(xllmSessionCommitCompactResponse(session, txn, response, issue), issue);
}

#define xl6EvaluateNormalized xllmCompactionEvaluateSummary
#define xl6CommitNormalized xl6CommitCompaction

/* Only the provider's immutable default table is returned by the
 * language class. Delegate selected stages from inside a callback. */
static inline bool xl6DefaultPlan(const xllm_compaction_ops* ops, xllm_session* writer, uint64_t previous,
                                   xllm_compaction_plan* plan)
{
    return ops->pPlan(writer, previous, plan, ops->pUserData);
}

static inline bool xl6DefaultSerialize(const xllm_compaction_ops* ops, xllm_session* writer,
                                        uint64_t from, uint64_t to, char** output)
{
    char* next = NULL;
    if (!ops->pSerialize(writer, from, to, &next, ops->pUserData)) return false;
    if (*output) xl6SessionFreeSummary(*output);
    *output = next;
    return true;
}

static inline bool xl6DefaultBuildPrompt(const xllm_compaction_ops* ops, xllm_session* writer,
                                          const char* previous, const char* candidates, char** output)
{
    char* next = NULL;
    if (!ops->pBuildPrompt(writer, previous, candidates, &next, ops->pUserData)) return false;
    if (*output) xl6SessionFreeSummary(*output);
    *output = next;
    return true;
}

static inline bool xl6DefaultEvaluate(const xllm_compaction_ops* ops, xllm_session* writer, const char* text,
                                       xllm_compaction_quality* quality)
{
    return ops->pEvaluate(writer, text, quality, ops->pUserData);
}

static inline bool xl6DefaultHasCommitted(const xllm_compaction_ops* ops) { return ops->pOnCommitted != NULL; }

static inline const char* xl6SessionOutputText(char** output) { return *output; }

#endif
