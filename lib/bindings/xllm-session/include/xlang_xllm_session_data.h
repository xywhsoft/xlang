#ifndef XLANG_XLLM_SESSION_DATA_H
#define XLANG_XLLM_SESSION_DATA_H

#include "xlang_xllm_session.h"
#include "xlang_xllm_data.h"
#include <__xl_runtime/xl6_foreign_view.h>
#include <string.h>

extern const XL6_ForeignViewDescriptorV1 xl6SessionPolicy;

/* The provider stores binding-only driver ownership in pTestCallData when
 * no test callback is installed. A worker leaves the native pClient alone.
 * A marker has no native client and is never a language-owned client. */
static inline bool xl6SessionWorkerActive(const xllm_session* writer)
{
    XL6SessionDriver driver = xl6SessionGetDriver(writer);
    return !driver.test && driver.client && !driver.client->native;
}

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
    (xllm_session* session, uint64_t uTurn, const char* sToolCallId, const char* sContent),
    (session, uTurn, sToolCallId, sContent))
XL6_SESSION_JOURNALED(bool, AddToolResultWithImage,
    (xllm_session* session, uint64_t uTurn, const char* sToolCallId, const char* sContent,
    const unsigned char* pImageBytes, size_t iImageSize, const char* sImageMime),
    (session, uTurn, sToolCallId, sContent, pImageBytes, iImageSize, sImageMime))
XL6_SESSION_JOURNALED(bool, AddReference,
    (xllm_session* session, uint64_t uTurn, const char* sSource, const char* sContent),
    (session, uTurn, sSource, sContent))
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
bool xl6SessionPathCopy(xllm_session_config*, xstrview);
void xl6SessionClearStyle(xllm_session_config*);
void xl6SessionClearPath(xllm_session_config*);
bool xl6SessionConfigFromProfile(xllm_session_config*, const xllm_model_profile*, xllm_error*);
int xl6SessionCopyConfig(const xllm_session*, xllm_session_config*, bool*);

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

/* Each writer holds its own reference to both active driver components. */
bool xl6SessionNativeCompact(xllm_session*, bool*, xllm_error*);
bool xl6SessionNativeLadder(xllm_session*, xllm_error*);
xllm_result xl6SessionNativeSend(xllm_session*, const char*, const xllm_stream_callbacks*, xllm_response**, xllm_error*);
typedef xllm_response* XL6TestResponse;

void xl6SessionDropTest(XL6SessionTestSlot* test);
int xl6SessionOpenTest(xllm_test_call_proc call, void* data, const XL6SessionCallbackOwner* owner,
                       xllm_error* issue, const xllm_session_config* config, xllm_session** output);
bool xl6SessionSetTest(xllm_session* writer, xllm_test_call_proc call, void* data,
                       const XL6SessionCallbackOwner* owner);
bool xl6SessionBindClient(xllm_session* writer, XL6XllmClient* client);
bool xl6SessionForwardDriver(xllm_session* writer, const xllm_session* source);

static inline bool xl6SessionTestCancelled(const xllm_request* request)
{
    return request->pCancel && xrtCancelRequested(request->pCancel);
}

static inline bool xl6SessionTestStreamReady(const xllm_stream_callbacks* callbacks)
{
    return callbacks->OnEvent != NULL;
}

static inline bool xl6SessionTestMessage(xllm_error* issue, xstrview message)
{
    if (message.Size >= sizeof(issue->sMessage) ||
        (message.Size && (!message.Data || memchr(message.Data, 0, message.Size)))) return false;
    if (message.Size) memcpy(issue->sMessage, message.Data, message.Size);
    issue->sMessage[message.Size] = 0;
    return true;
}

static inline bool xl6SessionTestText(xllm_response** output, const char* text,
                                      const xllm_usage* usage, unsigned int finish)
{
    const xllm_message input = {.eRole = XLLM_ROLE_ASSISTANT, .sContent = (char*)text};
    return xl6XllmReplyCopy(output, &input, usage, finish);
}

static inline xllm_result xl6SessionTestForward(xllm_response** output, XL6XllmClient* client,
                                                const xllm_request* request,
                                                const xllm_stream_callbacks* callbacks, xllm_error* issue)
{
    if (*output) return XLLM_RESULT_ERROR;
    XL6XllmOperation operation;
    xl6XllmEnter(&operation, client, NULL);
    xllm_result result = xllmClientComplete(client->native, request, callbacks, output, issue);
    xl6XllmLeave(&operation);
    return result;
}

static inline bool xl6SessionTestHasReply(xllm_response** output) { return *output != NULL; }

static inline void xl6SessionTestClear(xllm_response** output)
{
    xllmResponseDestroy(*output);
    *output = NULL;
}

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
    XL6SessionDriver driver = xl6SessionGetDriver(writer);
    XL6SessionCallbacks* slot = xl6SessionCallbacksOf(writer);
    XL6SessionStrategy* strategy = xl6SessionStrategyOf(writer);
    xllmSessionDestroy(writer);
    if (strategy) xl6SessionDropStrategy(strategy);
    if (slot) xl6SessionDropHooks(slot);
    if (driver.test) xl6SessionDropTest(driver.test);
    if (driver.client) xl6XllmReleaseClient(driver.client);
}

static inline int xl6SessionOpenBound(XL6XllmClient* client, xllm_error* issue,
                                      const xllm_session_config* config, xllm_session** output)
{
    *output = NULL;
    if (!xl6XllmRetainClient(client)) return -1;
    *output = xllmSessionCreateBound(config, client->native, issue);
    if (*output) xl6SessionSetDriverData(*output, client);
    else xl6XllmReleaseClient(client);
    return 0;
}

/* ForkAt copies the borrowed pointers, then emits SESSION_FORKED on
 * the child before returning. Its callback may rebind the parent. */
typedef struct XL6SessionForkRefs {
    XL6SessionDriver driver;
    XL6SessionCallbacks* callbacks;
    XL6SessionStrategy* strategy;
} XL6SessionForkRefs;

static inline bool xl6SessionPrepareFork(const xllm_session* source, XL6SessionForkRefs* held)
{
    XL6SessionDriver driver = xl6SessionGetDriver(source);
    XL6SessionCallbacks* slot = xl6SessionCallbacksOf(source);
    XL6SessionStrategy* strategy = xl6SessionStrategyOf(source);
    if ((driver.client && driver.client->references == SIZE_MAX) ||
        (driver.test && driver.test->writers == SIZE_MAX) || (slot && slot->writers == SIZE_MAX) ||
        (strategy && strategy->writers == SIZE_MAX)) {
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
    if (driver.test) {
        if (!driver.test->owner.Hold(driver.test->owner.reference.Data)) {
            if (strategy) xl6SessionDropStrategy(strategy);
            if (slot) xl6SessionDropHooks(slot);
            return false;
        }
        ++driver.test->writers;
    }
    if (driver.client && !xl6XllmRetainClient(driver.client)) {
        if (driver.test) xl6SessionDropTest(driver.test);
        if (strategy) xl6SessionDropStrategy(strategy);
        if (slot) xl6SessionDropHooks(slot);
        return false;
    }
    *held = (XL6SessionForkRefs){driver, slot, strategy};
    return true;
}

static inline int xl6SessionKeepFork(xllm_session* forked, XL6SessionForkRefs held, xllm_session** output)
{
    if (!forked) {
        if (held.strategy) xl6SessionDropStrategy(held.strategy);
        if (held.callbacks) xl6SessionDropHooks(held.callbacks);
        if (held.driver.test) xl6SessionDropTest(held.driver.test);
        if (held.driver.client) xl6XllmReleaseClient(held.driver.client);
    }
    *output = forked;
    return 0;
}

static inline XL6XllmCompletion* xl6SessionReserveCompletion(XL6XllmCompletion** output)
{
    XL6XllmCompletion* result = xrtMalloc(sizeof(*result));
    *output = result;
    if (result) result->response = NULL;
    else xrtSetErrorKind(XERR_MEMORY);
    return result;
}

static inline int xl6SessionDispatchRequest(xllm_session* writer, const xllm_request* request,
    const xllm_stream_callbacks* callbacks, XL6XllmCompletion** output, xllm_error* issue)
{
    XL6XllmCompletion* result = xl6SessionReserveCompletion(output);
    if (!result) return -1;
    XL6XllmOperation operation;
    xl6XllmEnter(&operation, xl6SessionGetDriver(writer).client, writer);
    result->result = xllmSessionDispatchRequest(writer, request, callbacks, &result->response, issue);
    xl6XllmCaptureInterruption(result);
    xl6XllmLeave(&operation);
    return 0;
}

static inline int xl6SessionComplete(xllm_session* writer, const xllm_stream_callbacks* callbacks,
                                      XL6XllmCompletion** output, xllm_error* issue)
{
    XL6XllmCompletion* result = xl6SessionReserveCompletion(output);
    if (!result) return -1;
    XL6XllmOperation operation;
    xl6XllmEnter(&operation, xl6SessionGetDriver(writer).client, writer);
    result->result = xllmSessionComplete(writer, callbacks, &result->response, issue);
    xl6XllmCaptureInterruption(result);
    xl6XllmLeave(&operation);
    return 0;
}

static inline int xl6SessionSend(xllm_session* writer, const char* text,
    const xllm_stream_callbacks* callbacks, XL6XllmCompletion** output, xllm_error* issue)
{
    XL6XllmCompletion* result = xl6SessionReserveCompletion(output);
    if (!result) return -1;
    XL6XllmOperation operation;
    xl6XllmEnter(&operation, xl6SessionGetDriver(writer).client, writer);
    result->result = xl6SessionNativeSend(writer, text, callbacks, &result->response, issue);
    xl6XllmCaptureInterruption(result);
    xl6XllmLeave(&operation);
    const xerror* error = xrtGetError();
    if (error) xl6SessionMatchJournalError(writer, error);
    return 0;
}

static inline int xl6SessionDispatchRequestEvents(xllm_session* writer, const xllm_request* request, xllm_error* issue,
    xllm_event_fn event, void* data, const XL6XllmCallbackOwner* owner, XL6XllmCompletion** output)
{
    (void)owner;
    const xllm_stream_callbacks callbacks = {data, event};
    return xl6SessionDispatchRequest(writer, request, &callbacks, output, issue);
}

static inline int xl6SessionSendEvents(xllm_session* writer, const char* text, xllm_error* issue,
    xllm_event_fn event, void* data, const XL6XllmCallbackOwner* owner, XL6XllmCompletion** output)
{
    (void)owner;
    const xllm_stream_callbacks callbacks = {data, event};
    return xl6SessionSend(writer, text, &callbacks, output, issue);
}

static inline int xl6SessionCompleteEvents(xllm_session* writer, xllm_error* issue,
    xllm_event_fn event, void* data, const XL6XllmCallbackOwner* owner, XL6XllmCompletion** output)
{
    (void)owner;
    const xllm_stream_callbacks callbacks = {data, event};
    return xl6SessionComplete(writer, &callbacks, output, issue);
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
XL6_SESSION_ENTRY(xl6SessionEntryRoleAt, pMessage->eRole, unsigned int)
XL6_SESSION_ENTRY(xl6SessionEntryContentAt, pMessage->sContent, const char*)
XL6_SESSION_ENTRY(xl6SessionEntryReasoningAt, pMessage->sReasoningContent, const char*)
XL6_SESSION_ENTRY(xl6SessionEntryToolCallIdAt, pMessage->sToolCallId, const char*)
XL6_SESSION_ENTRY(xl6SessionEntryNativeJsonAt, pMessage->sNative, const char*)
XL6_SESSION_ENTRY(xl6SessionEntryPartCountAt, pMessage->iPartCount, size_t)
XL6_SESSION_ENTRY(xl6SessionEntryToolCallCountAt, pMessage->iToolCallCount, size_t)
XL6_SESSION_ENTRY(xl6SessionEntryPartCapacityAt, pMessage->iPartCap, size_t)
XL6_SESSION_ENTRY(xl6SessionEntryToolCallCapacityAt, pMessage->iToolCallCap, size_t)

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
    const uint64_t* turn = NULL;
    const size_t* entries = NULL;
    const uint64_t* generation = xl6SessionRenderGeneration(session, &turn, &entries);
    XL6XllmRequestLoan* added = NULL;
    bool ok = xl6XllmRequestAttachLoan(request, writer, generation, turn, entries, &added);
    if (ok) {
        size_t before = request->iMessageCount;
        *built = xllmSessionBuildRequestView(session, request, issue);
        if (*built) xl6SessionCheckPrefix(session, request, before);
        /* A failed render can still append a borrowed prefix. */
        if (added && request->iMessageCount == before && request->pStablePrefixOwner != session)
            ok = xl6XllmRequestDropLoan(request, added);
    }
    return xl6ForeignViewCallEndV1(&call) && ok;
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

typedef struct XL6SessionCompactionResult {
    bool ok;
    bool compacted;
} XL6SessionCompactionResult;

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

#define xl6EvaluateNormalized xllmCompactionEvaluateSummary
#define xl6CommitNormalized xl6CommitCompaction

static inline void xl6MaybeCompact(xllm_session* session, xllm_error* issue, XL6SessionCompactionResult* output)
{
    XL6XllmOperation operation;
    xl6XllmEnter(&operation, xl6SessionGetDriver(session).client, session);
    output->ok = xl6SessionStorageResult(xl6SessionNativeCompact(session, &output->compacted, issue), issue);
    xl6XllmLeave(&operation);
}

static inline bool xl6OverflowLadder(xllm_session* session, xllm_error* issue)
{
    XL6XllmOperation operation;
    xl6XllmEnter(&operation, xl6SessionGetDriver(session).client, session);
    bool ok = xl6SessionStorageResult(xl6SessionNativeLadder(session, issue), issue);
    xl6XllmLeave(&operation);
    return ok;
}

extern const XL6_ForeignViewDescriptorV1 xl6RunSummaryPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RunOptionsPolicy;

static inline void xl6RunPolicyRollback(xllm_run_policy* value) { (void)value; }

typedef struct XL6SessionRunSummary {
    xllm_run_summary summary;
    xllm_result status;
    xerror* transportError;
} XL6SessionRunSummary;

static inline int xl6RunStatus(const xllm_run_summary* summary)
{
    return ((const XL6SessionRunSummary*)summary)->status;
}

static inline const char* xl6RunTransportMessage(const xllm_run_summary* summary)
{
    const XL6SessionRunSummary* item = (const XL6SessionRunSummary*)summary;
    return item->transportError ? xrtErrorMessage(item->transportError) : NULL;
}

static inline const char* xl6RunTransportDomain(const xllm_run_summary* summary)
{
    const XL6SessionRunSummary* item = (const XL6SessionRunSummary*)summary;
    return item->transportError ? xrtErrorDomain(item->transportError) : NULL;
}

static inline int xl6RunTransportCode(const xllm_run_summary* summary)
{
    const XL6SessionRunSummary* item = (const XL6SessionRunSummary*)summary;
    return item->transportError ? xrtErrorCode(item->transportError) : 0;
}

static inline int xl6RunTransportKind(const xllm_run_summary* summary)
{
    const XL6SessionRunSummary* item = (const XL6SessionRunSummary*)summary;
    return item->transportError ? (int)xrtErrorKind(item->transportError) : 0;
}

static inline bool xl6ToolCancelled(const xllm_executor_ctx* context)
{
    return context->pCancel && xrtCancelRequested(context->pCancel);
}

bool xl6ToolSetText(xllm_executor_result* output, xstrview text);
bool xl6ToolSetImage(xllm_executor_result* output, const uint8_t* bytes, size_t size, xstrview mime);
void xl6ToolClearImage(xllm_executor_result* output);
void xl6RunSummaryRelease(xllm_run_summary* summary);
#define xl6SessionRunDefault xl6SessionRun
int xl6SessionRunWithStream(xllm_session* writer, xllm_error* issue, xvalue* token, const XL6SessionRunInput* input,
    const xllm_run_policy* options, xllm_run_summary** output, const xllm_stream_callbacks* callbacks);

static inline int xl6SessionRun(xllm_session* writer, xllm_error* issue, xvalue* token, const XL6SessionRunInput* input,
                   const xllm_run_policy* options, xllm_run_summary** output)
{
    return xl6SessionRunWithStream(writer, issue, token, input, options, output, NULL);
}

#define xl6SessionRunEventsDefault xl6SessionRunEvents
static inline int xl6SessionRunEvents(xllm_session* writer, xllm_error* issue, xvalue* token, xllm_event_fn event,
    void* data, const XL6XllmCallbackOwner* owner, const XL6SessionRunInput* input,
    const xllm_run_policy* options, xllm_run_summary** output)
{
    (void)owner;
    const xllm_stream_callbacks callbacks = {data, event};
    return xl6SessionRunWithStream(writer, issue, token, input, options, output, &callbacks);
}

/* Only the provider's immutable default table is returned by the
 * language class. Delegate selected stages from inside a callback. */
static inline xllm_compact_decision xl6DefaultShould(const xllm_compaction_ops* ops, xllm_session* writer,
                                                      const xllm_session_stats* stats)
{
    return ops->pShouldCompact(writer, stats, ops->pUserData);
}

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

static inline bool xl6DefaultHasSummarize(const xllm_compaction_ops* ops) { return ops->pSummarize != NULL; }
static inline bool xl6DefaultHasCommitted(const xllm_compaction_ops* ops) { return ops->pOnCommitted != NULL; }

static inline const char* xl6SessionOutputText(char** output) { return *output; }

#endif
