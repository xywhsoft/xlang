#include <stdlib.h>
#include "xlang_xllm_session.h"
#include "xllm_time.h"
#include "test_allocator.h"

/* Only the private, single-threaded fixture redirects the vendor's CRT calls. */
static size_t allocated, resized, released, requested, live;

static void* trackAlloc(size_t size)
{
    void* result = malloc(size);
    ++allocated;
    requested += size;
    if (result) ++live;
    return result;
}

/* The resume array comes from plain calloc, outside the session hooks. */
static bool rejectBatch;
static bool batchHit;

bool xl6SessionTestBatch(bool arm)
{
    bool hit = batchHit;
    rejectBatch = arm;
    batchHit = false;
    return hit;
}

static void* trackCalloc(size_t count, size_t size)
{
    if (rejectBatch && count == 1 && size == sizeof(xllm_tool_call)) {
        rejectBatch = false;
        batchHit = true;
        return NULL;
    }
    void* result = calloc(count, size);
    ++allocated;
    requested += count * size;
    if (result) ++live;
    return result;
}

static void* trackResize(void* value, size_t size)
{
    bool fresh = !value;
    void* result = realloc(value, size);
    ++resized;
    requested += size;
    if (fresh && result) ++live;
    return result;
}

static void trackFree(void* value)
{
    if (value) {
        ++released;
        --live;
    }
    free(value);
}

#define malloc trackAlloc
#define calloc trackCalloc
#define realloc trackResize
#define free trackFree
#define XLLM_SESSION_TEST_FAULTS
#include "../../native/xllm_session.c"
#undef free
#undef realloc
#undef calloc
#undef malloc

void xl6SessionTestFail(size_t position) { xllm_session__test_alloc_fail(position); }
size_t xl6SessionTestReset(void)
{
    size_t n = xllm_session__test_alloc_count();
    xllm_session__test_alloc_reset();
    return n;
}
size_t xl6SessionTestLive(void) { return live; }

/* Single owner, no concurrent access in this fixture. Restore the live
 * count immediately after reaching the otherwise impractical boundary. */
unsigned int xl6SessionTestExchange(xllm_session_snapshot* snapshot, unsigned int count)
{
    return xrtAtomic32Exchange(&snapshot->tReferences, count, XMEMORY_ACQ_REL);
}

bool xl6SessionTestTarget(const xllm_request* target, const XL6XllmSharedMessage* message,
                          const XL6XllmSharedTools* tools, bool replaced)
{
    size_t count = replaced ? 1 : 2;
    return message->references == count && tools->references == count &&
           (target->pCancel != NULL) == !replaced &&
           (target->pbMessageBorrowed != NULL) == !replaced &&
           (target->pbToolBorrowed != NULL) == !replaced;
}

void xl6SessionTestStorage(unsigned int operation, bool shortWrite)
{
    xllm_session__test_storage_fail((xllm_session_test_storage_operation)operation,
        shortWrite ? XLLM_SESSION_TEST_STORAGE_MODE_SHORT_WRITE : XLLM_SESSION_TEST_STORAGE_MODE_FAIL, 1);
}

size_t xl6SessionTestStorageReset(void)
{
    size_t count = xllm_session__test_storage_fault_state.iSeen;
    xllm_session__test_storage_reset();
    return count;
}

/* The upstream test point fires only during a synchronous restore in this fixture. */
#include <__xl_runtime/xl6_native_handle.h>
bool xl6SessionTestCancelAfterOne(xvalue* token)
{
    XL6_NativeHandleAccessV1 access = {0};
    xvalue* handle = xrtValueObjectGet(token, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6CancellationTokenHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return false;
    xllm_session__test_restore_cancel = xrtCancelRef(access.raw);
    xllm_session__test_restore_cancel_after = 1;
    return xl6NativeHandleAccessEndV1(&access) && xllm_session__test_restore_cancel;
}

void xl6SessionTestCancelReset(void)
{
    if (xllm_session__test_restore_cancel) xrtCancelDestroy(xllm_session__test_restore_cancel);
    xllm_session__test_restore_cancel = NULL;
    xllm_session__test_restore_cancel_after = 0;
}

/* Same two input spans and the original allocator hooks. No foreign owner. */
bool xl6SessionTestNativeRestore(const void* snapshot, size_t snapshotSize, const void* journal,
                                  size_t journalSize, xllm_error* issue)
{
    xllm_session* restored = xllmSessionRestore(snapshot, snapshotSize, journal, journalSize, NULL, issue);
    if (!restored) {
        xrtClearError();
        return false;
    }
    xllmSessionDestroy(restored);
    return true;
}

/* Access the creator-thread driver count only in this test image. */
size_t xl6SessionTestClientRefs(const XL6XllmClient* client)
{
    return client->references;
}

static bool summarize(xllm_session* writer, const char* prompt, char** text,
                      xllm_usage* usage, void* data)
{
    (void)writer;
    (void)data;
    (void)prompt;
    usage->uInputTokens = 193;
    usage->uOutputTokens = 90;
    *text = xllm_session__strdup("## Goal\nExport records.\n## Constraints & Preferences\nKeep the input order.\n"
        "## Progress\nThe empty case passed.\n## Key Decisions\nUse the existing column names.\n"
        "## Next Steps\nVerify the row count and the order of two example records.\n"
        "## Critical Context\nThe next test needs Unicode input.");
    return *text != NULL;
}

bool xl6SessionTestSummarizer(xllm_session* writer)
{
    /* A native operation table can have its own opaque data. It has no
     * binding owner to retain, trace or release on recovery. */
    static int nativeContext;
    static const xllm_compaction_ops ops = {.pSummarize = summarize, .pUserData = &nativeContext};
    return xllmSessionSetCompactionOps(writer, &ops);
}

bool xl6SessionTestIdlePlan(const xllm_session* writer)
{
    return !writer->pActiveCompaction;
}

/* This fixture only inserts plain, unpruned user messages. */
bool xl6SessionTestBorrow(const xllm_session* writer, const xllm_request* request, size_t count)
{
    if (request->iMessageCount != count || writer->iEntryCount < count ||
        xl6XllmRequestHasLoans(request) != (count != 0)) return false;
    for (size_t i = 0; i < count; ++i)
        if (!request->pbMessageBorrowed || !request->pbMessageBorrowed[i] ||
            !request->pMessages[i].sContent ||
            request->pMessages[i].sContent != writer->pEntries[i].tMessage.sContent) return false;
    return true;
}
