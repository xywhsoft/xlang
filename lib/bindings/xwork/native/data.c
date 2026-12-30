#include "xlang_xwork_skill_catalog.h"
#include "xlang_xwork_skills.h"
#include "xlang_xwork_schedule.h"
#include "xlang_xwork_catalog.h"
#include <__xl_runtime/xl6_native_handle.h>

static bool freeRecord(void* raw)
{
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkErrorPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.error", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static bool destroySkill(void* raw)
{
    xworkSkillDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkSkillPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.skill", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySkill, .DestroyUnadopted = destroySkill
};

static bool destroySkillOutput(void* raw)
{
    xl6WorkDropSkillOutput(raw);
    return freeRecord(raw);
}

const XL6_ForeignViewDescriptorV1 xl6WorkSkillOutputPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.skill-output", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySkillOutput, .DestroyUnadopted = destroySkillOutput
};

/* Catalogs are immutable and confined to the foreign view's creator thread.
 * A page keeps the backing entries alive independently of the catalog view. */
struct XL6WorkSkillCatalog {
    xwork_skill_catalog* native;
    size_t references;
};

struct XL6WorkSkillAccess {
    XL6WorkSkillCallbacks callbacks;
    XL6SessionCallbackOwner owner;
    uint64_t thread;
};

int xl6WorkOpenSkillCatalog(const xwork_skill_source* sources, size_t count, xwork_error* issue,
                            XL6WorkSkillCatalog** result)
{
    *result = NULL;
    xwork_skill_catalog* native = xworkSkillCatalogCreate(sources, count, issue);
    if (!native) return 0;
    XL6WorkSkillCatalog* catalog = xrtMalloc(sizeof(*catalog));
    if (!catalog) {
        xworkSkillCatalogDestroy(native);
        return -1;
    }
    *catalog = (XL6WorkSkillCatalog){native, 1};
    *result = catalog;
    return 0;
}

void xl6WorkDropSkillCatalog(XL6WorkSkillCatalog* catalog)
{
    if (catalog && !--catalog->references) {
        xworkSkillCatalogDestroy(catalog->native);
        xrtFree(catalog);
    }
}

static bool destroySkillCatalog(void* raw)
{
    xl6WorkDropSkillCatalog(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkSkillCatalogPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.skill-catalog", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySkillCatalog, .DestroyUnadopted = destroySkillCatalog
};

void xl6WorkDropSkillPage(XL6WorkSkillPage* page)
{
    if (!page) return;
    xl6WorkDropSkillCatalog(page->owner);
    xrtFree(page);
}

static bool destroySkillPage(void* raw)
{
    xl6WorkDropSkillPage(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkSkillPagePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.skill-page", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySkillPage, .DestroyUnadopted = destroySkillPage
};

int xl6WorkOpenSkillAccess(const XL6WorkSkillCallbacks* callbacks, const XL6SessionCallbackOwner* owner,
                           XL6WorkSkillAccess** result)
{
    *result = NULL;
    if (!callbacks || !callbacks->allow || !callbacks->user || !owner ||
        !owner->reference.Data || !owner->Hold || !owner->Drop) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    XL6WorkSkillAccess* access = xrtMalloc(sizeof(*access));
    if (!access) return -1;
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(access);
        return -1;
    }
    *access = (XL6WorkSkillAccess){*callbacks, *owner, xrtThreadCurrentId()};
    *result = access;
    return 0;
}

static bool destroySkillAccess(void* raw)
{
    XL6WorkSkillAccess* access = raw;
    if (access) {
        (void)access->owner.Drop(access->owner.reference.Data);
        xrtFree(access);
    }
    return true;
}

void xl6WorkDropSkillAccess(XL6WorkSkillAccess* access)
{
    (void)destroySkillAccess(access);
}

static bool traceSkillAccess(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6WorkSkillAccess* access = raw;
    return visit(access->owner.reference, context);
}

const XL6_ForeignViewDescriptorV1 xl6WorkSkillAccessPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.skill-access", .watchAlignment = 1, .callAlignment = 1,
    .TraceRaw = traceSkillAccess, .Destroy = destroySkillAccess, .DestroyUnadopted = destroySkillAccess
};

static bool skillAllowed(void* raw, const xwork_skill_selection* item, xwork_skill_requirement kind,
                         const char* name)
{
    XL6WorkSkillAccess* access = raw;
    if (access->thread != xrtThreadCurrentId()) return false;
    XL6WorkSkillRequest request = {.item = item, .requirement = kind, .name = name};
    return access->callbacks.allow(&request, access->callbacks.user) && !request.invalid;
}

/* Transfer exactly one xrtFree-compatible buffer to XWORK. Even when the
 * reader fails after supplying it, XWORK consumes that buffer. */
bool xl6WorkSkillSupply(XL6WorkSkillRequest* request, const uint8_t* data, size_t size)
{
    if (!request->data || request->supplied || request->invalid || size > request->limit ||
        (size && !data)) {
        request->invalid = true;
        return false;
    }
    if (size) {
        *request->data = xrtMalloc(size);
        if (!*request->data) {
            request->invalid = true;
            return false;
        }
        memcpy(*request->data, data, size);
    }
    *request->bytes = size;
    request->supplied = true;
    return true;
}

static bool skillRead(void* raw, const xwork_skill_selection* item, const char* path, size_t limit,
                      void** data, size_t* bytes)
{
    XL6WorkSkillAccess* access = raw;
    if (access->thread != xrtThreadCurrentId() || !access->callbacks.read) return false;
    *data = NULL;
    *bytes = 0;
    XL6WorkSkillRequest request = {.item = item, .requirement = XWORK_SKILL_READ_RESOURCE, .name = path,
                                   .limit = limit, .data = data, .bytes = bytes};
    return access->callbacks.read(&request, access->callbacks.user) && request.supplied && !request.invalid;
}

static xwork_skill_access skillAccess(XL6WorkSkillAccess* access, bool userSelected)
{
    return (xwork_skill_access){.Data = access, .OnAllow = skillAllowed,
                                .OnRead = access->callbacks.read ? skillRead : NULL,
                                .UserSelected = userSelected};
}

bool xl6WorkSkillSearchInto(XL6WorkSkillCatalog* catalog, XL6WorkSkillAccess* access,
                            XL6WorkSkillPage* page, const char* query, size_t cursor, bool userSelected)
{
    if (page->busy || strlen(query) > 1024) return false;
    XL6WorkSkillCatalog* previous = page->owner;
    if (catalog != previous) {
        if (catalog->references == SIZE_MAX) return false;
        ++catalog->references;
    }
    /* Policy callbacks can inspect the same page. Hide partial results and
     * reject nested writes until every borrowed pointer has a stable owner. */
    page->busy = true;
    page->count = 0;
    page->index = 0;
    xwork_skill_access checks = skillAccess(access, userSelected);
    size_t stored = xworkSkillSearch(catalog->native, &checks, query, &cursor, page->items, page->capacity);
    page->owner = catalog;
    page->cursor = cursor;
    page->count = stored;
    page->busy = false;
    if (catalog != previous) xl6WorkDropSkillCatalog(previous);
    return true;
}

int xl6WorkSkillSearch(XL6WorkSkillCatalog* catalog, XL6WorkSkillAccess* access, const char* query,
                       size_t cursor, size_t capacity, bool userSelected, XL6WorkSkillPage** result)
{
    *result = NULL;
    if (!capacity || capacity > 1024) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    XL6WorkSkillPage* page = xrtMalloc(sizeof(*page) + capacity * sizeof(*page->items));
    if (!page) return -1;
    *page = (XL6WorkSkillPage){.capacity = capacity};
    if (!xl6WorkSkillSearchInto(catalog, access, page, query, cursor, userSelected)) {
        xrtFree(page);
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    *result = page;
    return 0;
}

bool xl6WorkSkillInvoke(XL6WorkSkillCatalog* catalog, XL6WorkSkillAccess* access, const char* id,
                        const char* digest, const char* arguments, XL6WorkSkillOutput* out,
                        xwork_error* issue, bool userSelected)
{
    xwork_skill_access checks = skillAccess(access, userSelected);
    char* text = xworkSkillInvoke(catalog->native, &checks, id, digest, arguments, issue);
    return xl6WorkSkillSetText(out, text);
}

bool xl6WorkSkillRead(XL6WorkSkillCatalog* catalog, XL6WorkSkillAccess* access, const char* id,
                      const char* digest, const char* path, size_t limit, XL6WorkSkillOutput* out,
                      xwork_error* issue, bool userSelected)
{
    xwork_skill_access checks = skillAccess(access, userSelected);
    void* data = NULL;
    size_t size = 0;
    bool ok = xworkSkillRead(catalog->native, &checks, id, digest, path, limit, &data, &size, issue);
    xl6WorkDropSkillOutput(out);
    if (ok) {
        out->data = data;
        out->size = size;
    }
    return ok;
}

static bool destroyRuntime(void* raw)
{
    xworkRuntimeRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkRuntimePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.runtime", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRuntime, .DestroyUnadopted = destroyRuntime
};

static bool destroyToolCatalog(void* raw)
{
    xworkToolCatalogRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkToolCatalogPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.tool-catalog", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyToolCatalog, .DestroyUnadopted = destroyToolCatalog
};

static bool destroyTaskSnapshot(void* raw)
{
    xworkTaskSnapshotRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkTaskSnapshotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.task-snapshot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyTaskSnapshot, .DestroyUnadopted = destroyTaskSnapshot,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

static bool destroyEventSnapshot(void* raw)
{
    xworkEventSnapshotRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkEventSnapshotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.event-snapshot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyEventSnapshot, .DestroyUnadopted = destroyEventSnapshot,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

const XL6_ForeignViewDescriptorV1 xl6WorkScheduledPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.scheduled-task-config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static bool destroyTaskInfo(void* raw)
{
    XL6WorkTaskInfo* info = raw;
    if (info->owner) xworkTaskSnapshotRelease(info->owner);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkTaskInfoPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.task-info", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyTaskInfo, .DestroyUnadopted = destroyTaskInfo
};

static bool destroyOutput(void* raw)
{
    xworkTaskOutputUnit(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkTaskOutputPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.task-output", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyOutput, .DestroyUnadopted = destroyOutput
};

const XL6_ForeignViewDescriptorV1 xl6WorkTaskEventsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.task-events", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

int xl6WorkWait(xwork_runtime* runtime, const uint64_t* ids, size_t count, unsigned int mode, uint64_t deadline,
                xvalue* token, xwork_error* issue, XL6WorkTaskWait* output)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (token) {
        xvalue* handle = xrtValueObjectGet(token, XRT_STR_LITERAL("handle"));
        if (!xl6NativeHandleAccessBeginV1(handle, xl6CancellationTokenHandlePolicyV1Get(),
                XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return 0;
    }
    output->result = xworkRuntimeWaitTasks(runtime, ids, count, mode, deadline, token ? access.raw : NULL,
                                           &output->completedTaskId, issue);
    return !token || xl6NativeHandleAccessEndV1(&access);
}

static bool destroyEvent(void* raw)
{
    XL6WorkEvent* event = raw;
    if (event->owner) xworkEventSnapshotRelease(event->owner);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkEventPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.runtime-event", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyEvent, .DestroyUnadopted = destroyEvent
};

const XL6_ForeignViewDescriptorV1 xl6WorkScheduleConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.schedule-config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static bool destroyScheduleInfo(void* raw)
{
    XL6WorkScheduleInfo* output = raw;
    if (output->owner) xworkRuntimeRelease(output->owner);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkScheduleInfoPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.schedule-info", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyScheduleInfo, .DestroyUnadopted = destroyScheduleInfo
};

static bool destroyScheduleClaim(void* raw)
{
    XL6WorkScheduleClaim* output = raw;
    if (output->owner) xworkRuntimeRelease(output->owner);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkScheduleClaimPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.schedule-claim", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyScheduleClaim, .DestroyUnadopted = destroyScheduleClaim
};

static bool destroyToolOutput(void* raw)
{
    xworkToolOutputUnit(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkToolOutputPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.tool-output", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyToolOutput, .DestroyUnadopted = destroyToolOutput
};

static bool destroyFileScope(void* raw)
{
    xworkFileScopeRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkFileScopePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.file-scope", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyFileScope, .DestroyUnadopted = destroyFileScope,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

static bool destroyArtifactStore(void* raw)
{
    xworkArtifactStoreRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkArtifactStorePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.artifact-store", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyArtifactStore, .DestroyUnadopted = destroyArtifactStore
};

const XL6_ForeignViewDescriptorV1 xl6WorkProcessOptionsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.process-options", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static bool destroyProcessOutput(void* raw)
{
    xworkProcessOutputDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkProcessOutputPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.process-output", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyProcessOutput, .DestroyUnadopted = destroyProcessOutput
};

static bool destroyOutputSnapshot(void* raw)
{
    xrtValueRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkOutputSnapshotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.output-snapshot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyOutputSnapshot, .DestroyUnadopted = destroyOutputSnapshot
};

const XL6_ForeignViewDescriptorV1 xl6WorkAgentDefinitionConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.definition-config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static bool destroyDefinition(void* raw)
{
    xworkAgentDefinitionRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkAgentDefinitionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.definition", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyDefinition, .DestroyUnadopted = destroyDefinition,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

const XL6_ForeignViewDescriptorV1 xl6WorkAgentOptionsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.agent-options", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static bool retainReference(xatomic32* references);

struct XL6WorkObserver {
    xatomic32 references;
    uint64_t thread;
    XL6SessionCallbackOwner owner;
    XL6WorkAgentCallbacks callbacks;
    size_t bindings;
    bool dispatching;
};

/* The model route outlives the script callback. Keep one slot with each
 * model observer. A nested attempt can borrow the same observer while
 * the outer request is still using its header. */
typedef struct XL6WorkRouteLease {
    xllm_header header;
    char key[97], identity[65];
    uint32_t streamRetryLimit;
    bool correctArguments;
    bool perStep;
    bool allowHeaderEof;
    XL6WorkObserver* owner;
} XL6WorkRouteLease;

typedef struct XL6WorkModelObserver {
    XL6WorkObserver base;
    XL6WorkRouteLease lease;
} XL6WorkModelObserver;

/* Native agents, including child agents, retain only the allocation. All
 * closure access and final language cleanup stay on the creating thread. */
static bool retainObserver(void* raw)
{
    return retainReference(&((XL6WorkObserver*)raw)->references);
}

static void releaseObserver(void* raw)
{
    XL6WorkObserver* observer = raw;
    if (xrtAtomic32FetchSub(&observer->references, 1, XMEMORY_SEQ_CST) == 1)
        xrtFree(observer);
}

/* Native children retain only the shell. Each managed binding also owns a
 * callback reference, traced by its view. Closing the builder cannot detach
 * a group while one of its agents still needs it. */
static bool attachObserver(XL6WorkObserver* observer)
{
    if (xrtThreadCurrentId() != observer->thread || !observer->bindings || observer->dispatching) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    if (!retainObserver(observer)) { xrtSetErrorKind(XERR_RANGE); return false; }
    if (!observer->owner.Hold(observer->owner.reference.Data)) {
        releaseObserver(observer);
        return false;
    }
    ++observer->bindings;
    return true;
}

static void detachObserver(XL6WorkObserver* observer)
{
    if (!observer) return;
    XL6SessionCallbackOwner owner = observer->owner;
    if (--observer->bindings == 0) {
        observer->callbacks = (XL6WorkAgentCallbacks){0};
        observer->owner = (XL6SessionCallbackOwner){0};
    }
    (void)owner.Drop(owner.reference.Data);
    releaseObserver(observer);
}

void xl6WorkDropCallbacks(XL6WorkObserver* observer) { detachObserver(observer); }

static bool destroyCallbacks(void* raw)
{
    detachObserver(raw);
    return true;
}

static bool traceCallbacks(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6WorkObserver* observer = raw;
    return visit(observer->owner.reference, context);
}

const XL6_ForeignViewDescriptorV1 xl6WorkCallbacksPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.agent-callbacks", .watchAlignment = 1, .callAlignment = 1,
    .TraceRaw = traceCallbacks, .Destroy = destroyCallbacks, .DestroyUnadopted = destroyCallbacks
};

int xl6WorkNewCallbacks(const XL6WorkAgentCallbacks* callbacks, const XL6SessionCallbackOwner* owner,
                        XL6WorkObserver** output)
{
    *output = NULL;
    if (!callbacks || !callbacks->user || !owner || !owner->reference.Data || !owner->Hold || !owner->Drop ||
        (!callbacks->observe && !callbacks->permission && !callbacks->approval && !callbacks->hook && !callbacks->model && !callbacks->extension)) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    XL6WorkObserver* observer = xrtCalloc(1, callbacks->model ? sizeof(XL6WorkModelObserver) : sizeof(*observer));
    if (!observer) return -1;
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(observer);
        return -1;
    }
    xrtAtomic32Init(&observer->references, 1);
    observer->thread = xrtThreadCurrentId();
    observer->owner = *owner;
    observer->bindings = 1;
    observer->callbacks = *callbacks;
    *output = observer;
    return 0;
}

static XL6WorkObserver* newObserver(XL6WorkObserve callback, void* user, const XL6SessionCallbackOwner* owner)
{
    const XL6WorkAgentCallbacks callbacks = {.observe = callback, .user = user};
    XL6WorkObserver* observer;
    if (xl6WorkNewCallbacks(&callbacks, owner, &observer)) return NULL;
    return observer;
}

/* Never consult mutable language state off thread, even when a native
 * subagent still has an owner reference after the last managed close. */
static bool enterObserver(XL6WorkObserver* observer)
{
    if (xrtThreadCurrentId() != observer->thread || !observer->bindings || observer->dispatching) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    if (!observer->owner.Hold(observer->owner.reference.Data)) return false;
    observer->dispatching = true;
    return true;
}

static void leaveObserver(XL6WorkObserver* observer, XL6SessionCallbackOwner owner)
{
    observer->dispatching = false;
    (void)owner.Drop(owner.reference.Data);
}

static bool observeEvent(void* data, const xwork_event* event)
{
    XL6WorkObserver* observer = data;
    if (!enterObserver(observer)) return false;
    XL6SessionCallbackOwner owner = observer->owner;
    const XL6WorkEvent view = {.value = *event};
    bool ok = observer->callbacks.observe(&view, observer->callbacks.user);
    leaveObserver(observer, owner);
    return ok;
}

static bool interruptedDraft(const xllm_error* error, bool perStep)
{
    if (error->eCode == XLLM_ERROR_INCOMPLETE_RESPONSE ||
        (error->eCode == XLLM_ERROR_NETWORK && error->tDiagnostics.bModelDataDelivered))
        return true;
    if (!perStep) return false;
    /* XWORK still checks the attempt, body failure, cancellation and deadline. */
    return xworkModelToolDraftFault(error) || xworkModelIdleStream(error) ||
        (error->eCode == XLLM_ERROR_TIMEOUT && error->tDiagnostics.bOpenDraft) ||
        (error->eCode == XLLM_ERROR_NETWORK && error->tDiagnostics.uResponseStatus == 200 &&
         !error->tDiagnostics.bIdempotencyKeyPresent && !error->sProviderCode[0] &&
         !error->sProviderType[0] && !strcmp(error->tDiagnostics.sTransportPhase, "body") &&
         !strcmp(error->tDiagnostics.sTransportError, "http_protocol"));
}

static void routeFailure(void* data, const xllm_error* error, bool exchanged, xwork_model_failure* failure)
{
    const XL6WorkRouteLease* lease = data;
    if (!exchanged || !error) {
        failure->eMode = XWORK_MODEL_RETRY_DENY;
    } else if (lease->correctArguments && error->eCode == XLLM_ERROR_TOOL_ARGUMENTS) {
        failure->eMode = XWORK_MODEL_RETRY_ARGUMENTS;
    } else if (lease->allowHeaderEof && xworkModelHeaderEof(error)) {
        failure->eMode = lease->perStep ? XWORK_MODEL_RETRY_HEADER_EOF_STEP : XWORK_MODEL_RETRY_HEADER_EOF;
        failure->uStreamRetryLimit = lease->streamRetryLimit;
    } else if (lease->streamRetryLimit && interruptedDraft(error, lease->perStep)) {
        failure->eMode = lease->perStep ? XWORK_MODEL_RETRY_STREAM_STEP : XWORK_MODEL_RETRY_STREAM;
        failure->uStreamRetryLimit = lease->streamRetryLimit;
    } else if (lease->header.sName) {
        /* XWORK verifies status, delivery, receipt identity and deadlines. */
        failure->eMode = XWORK_MODEL_RETRY_RECONNECT;
    }
}

static void releaseRoute(void* data, xllm_result result, const xllm_usage* usage,
                             uint64_t estimate, const xllm_error* error)
{
    (void)result;
    (void)usage;
    (void)estimate;
    (void)error;
    XL6WorkRouteLease* lease = data;
    XL6WorkObserver* observer = lease->owner;
    if (lease == &((XL6WorkModelObserver*)observer)->lease)
        lease->owner = NULL;
    else
        xrtFree(lease);
    releaseObserver(observer);
}

/* Both opt-ins share a single lease. Validate arguments before retaining it.
 * The embedded slot can be reused for a different policy on the next attempt. */
static XL6WorkRouteLease* modelLease(xwork_model_route* route)
{
    if (!route || !route->pLease) return NULL;
    if (route->Release == releaseRoute && route->OnFailure == routeFailure) return route->pLease;
    if (route->Release || route->OnFailure) return NULL;
    XL6WorkObserver* observer = route->pLease;
    XL6WorkRouteLease* lease = &((XL6WorkModelObserver*)observer)->lease;
    if (!retainObserver(observer)) return NULL;
    if (lease->owner) {
        lease = xrtMalloc(sizeof(*lease));
        if (!lease) {
            releaseObserver(observer);
            return NULL;
        }
    }
    memset(lease, 0, sizeof(*lease));
    lease->owner = observer;
    route->pLease = lease;
    route->OnFailure = routeFailure;
    route->Release = releaseRoute;
    return lease;
}

static bool enableRecovery(xwork_model_route* route, uint32_t streamRetryLimit, bool correctArguments, bool perStep)
{
    if (!streamRetryLimit && !correctArguments) return false;
    XL6WorkRouteLease* lease = modelLease(route);
    if (!lease || lease->streamRetryLimit || lease->correctArguments) return false;
    lease->streamRetryLimit = streamRetryLimit;
    lease->correctArguments = correctArguments;
    lease->perStep = perStep;
    return true;
}

bool xl6WorkEnableDraftRecovery(xwork_model_route* route, unsigned int streamRetryLimit, bool correctArguments)
{
    return enableRecovery(route, streamRetryLimit, correctArguments, false);
}

bool xl6WorkEnableStepRecovery(xwork_model_route* route, unsigned int streamRetryLimit, bool correctArguments)
{
    return enableRecovery(route, streamRetryLimit, correctArguments, true);
}

bool xl6WorkAllowHeaderEofRecovery(xwork_model_route* route)
{
    /* A complete upload may already have been billed. Require separate consent
     * on this lease and share its existing stream budget. */
    if (!route || route->Release != releaseRoute || route->OnFailure != routeFailure) return false;
    XL6WorkRouteLease* lease = route->pLease;
    if (!lease || !lease->streamRetryLimit || lease->allowHeaderEof) return false;
    lease->allowHeaderEof = true;
    return true;
}

bool xl6WorkEnableReconnect(xwork_model_route* route, xstrview key, xstrview identity)
{
    XL6WorkRouteLease* lease;
    if (!route || route->pHeaders || route->iHeaderCount || route->sReplayIdentity) return false;
    if (!key.Data || !key.Size || key.Size >= sizeof(lease->key) ||
        !identity.Data || !identity.Size || identity.Size >= sizeof(lease->identity)) return false;
    for (size_t i = 0; i < key.Size; ++i) {
        unsigned char c = (unsigned char)key.Data[i];
        if (c < 33 || c > 126) return false;
    }
    for (size_t i = 0; i < identity.Size; ++i) {
        unsigned char c = (unsigned char)identity.Data[i];
        if (c < 32 || c == 127) return false;
    }
    if (identity.Data[0] == ' ' || identity.Data[identity.Size - 1] == ' ') return false;
    lease = modelLease(route);
    if (!lease) return false;
    memcpy(lease->key, key.Data, key.Size);
    lease->key[key.Size] = '\0';
    memcpy(lease->identity, identity.Data, identity.Size);
    lease->identity[identity.Size] = '\0';
    lease->header = (xllm_header){"Idempotency-Key", lease->key};
    route->pHeaders = &lease->header;
    route->iHeaderCount = 1;
    route->sReplayIdentity = lease->identity;
    return true;
}

/* A forwarded streaming request may synchronously re-enter the event
 * adapter. Keep agent methods blocked for the full model invocation. */
static bool acquireModel(void* data, const xwork_model_attempt* attempt,
                         xwork_model_route* route, xllm_error* error)
{
    XL6WorkObserver* observer = data;
    if (!enterObserver(observer)) return false;
    XL6SessionCallbackOwner owner = observer->owner;
    route->pLease = observer;
    bool ok = observer->callbacks.model(attempt, route, observer->callbacks.user);
    if (!route->Release) route->pLease = NULL;
    leaveObserver(observer, owner);
    if (!ok && error && error->eCode == XLLM_ERROR_NONE) {
        error->eCode = XLLM_ERROR_HOOK;
        memcpy(error->sMessage, "model route refused", sizeof("model route refused"));
    }
    return ok;
}

/* Final destruction may happen on a worker or during language cleanup.
 * The normal retain/release pair handles that phase without invoking script. */
static xwork_result agentExtension(void* data, xwork_agent_extension_context* context, xwork_error* error)
{
    if (context->ePhase == XWORK_AGENT_EXTENSION_RELEASE) return XWORK_RESULT_OK;
    XL6WorkObserver* observer = data;
    int status = XWORK_RESULT_ERROR;
    if (enterObserver(observer)) {
        XL6SessionCallbackOwner owner = observer->owner;
        status = observer->callbacks.extension(context, observer->callbacks.user);
        leaveObserver(observer, owner);
    }
    if (status == XWORK_RESULT_OK) return XWORK_RESULT_OK;
    if (status > XWORK_RESULT_OK || status < XWORK_RESULT_TIMEOUT) status = XWORK_RESULT_ERROR;
    if (error) {
        xworkErrorInit(error);
        error->eCode = status == XWORK_RESULT_TIMEOUT ? XWORK_ERROR_TIMEOUT :
                       status == XWORK_RESULT_CANCELLED ? XWORK_ERROR_CANCELLED :
                       status == XWORK_RESULT_LIMIT ? XWORK_ERROR_LIMIT : XWORK_ERROR_POLICY;
        memcpy(error->sMessage, "agent extension stopped", sizeof("agent extension stopped"));
    }
    return (xwork_result)status;
}

static bool approveTool(void* data, const char* tool, xwork_tool_effects effects, const char* arguments)
{
    XL6WorkObserver* observer = data;
    if (!enterObserver(observer)) return false;
    XL6SessionCallbackOwner owner = observer->owner;
    const XL6WorkApproval request = {tool, effects, arguments};
    bool ok = observer->callbacks.approval(&request, observer->callbacks.user);
    leaveObserver(observer, owner);
    return ok;
}

static xwork_permission_decision checkPermission(void* data, const xwork_permission_request* request)
{
    XL6WorkObserver* observer = data;
    if (!enterObserver(observer)) return XWORK_PERMISSION_DENY;
    XL6SessionCallbackOwner owner = observer->owner;
    int decision = observer->callbacks.permission(request, observer->callbacks.user);
    leaveObserver(observer, owner);
    if (decision == XWORK_PERMISSION_DEFAULT || decision == XWORK_PERMISSION_ALLOW)
        return (xwork_permission_decision)decision;
    return XWORK_PERMISSION_DENY;
}

static xwork_hook_action toolHook(void* data, const xwork_hook_event* event)
{
    XL6WorkObserver* observer = data;
    if (!enterObserver(observer)) return XWORK_HOOK_CANCEL;
    XL6SessionCallbackOwner owner = observer->owner;
    int action = observer->callbacks.hook(event, observer->callbacks.user);
    leaveObserver(observer, owner);
    if (action == XWORK_HOOK_CONTINUE || action == XWORK_HOOK_DENY) return (xwork_hook_action)action;
    return XWORK_HOOK_CANCEL;
}

static bool destroyAgent(void* raw)
{
    XL6WorkAgent* agent = raw;
    if (agent->native) xworkAgentDestroy(agent->native);
    detachObserver(agent->observer);
    xl6WorkDropProcessOwner(agent->processOwner);
    while (agent->mcpClients) {
        XL6WorkMcpLink* link = agent->mcpClients;
        agent->mcpClients = link->next;
        xl6WorkDropMcpClient(link->client);
        xrtFree(link);
    }
    if (agent->client) xl6XllmReleaseClient(agent->client);
    if (agent->session && !xl6ForeignViewReleaseV1(agent->session) && !xrtGetError())
        xrtSetErrorKind(XERR_STATE);
    xrtFree(agent);
    return true;
}

void xl6WorkDropAgent(XL6WorkAgent* agent)
{
    if (agent) (void)destroyAgent(agent);
}

static bool traceAgent(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6WorkAgent* agent = raw;
    return (!agent->observer || visit(agent->observer->owner.reference, context)) &&
           visit(xl6ForeignViewOwnershipV1(agent->session), context) &&
           xl6XllmTraceClient(agent->client, visit, context);
}

static bool agentBusy(const void* raw)
{
    return ((const XL6WorkAgent*)raw)->active != 0;
}

static bool requestAgentClose(void* raw)
{
    if (!((XL6WorkAgent*)raw)->dependents) return true;
    xrtSetErrorKind(XERR_STATE);
    return false;
}

static bool beginAgent(void* raw, void* storage)
{
    XL6WorkAgent* agent = raw;
    XL6WorkAgentScope* scope = storage;
    if (agent->observer && agent->observer->dispatching) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    if (agent->active == SIZE_MAX) { xrtSetErrorKind(XERR_RANGE); return false; }
    if (!xl6ForeignViewCallBeginV1(agent->session, &scope->writer,
                                    &scope->writerScope, sizeof(scope->writerScope))) return false;
    ++agent->active;
    scope->agent = agent;
    return true;
}

static bool endAgent(void* storage)
{
    XL6WorkAgentScope* scope = storage;
    bool ok = xl6ForeignViewCallEndV1(&scope->writer);
    --scope->agent->active;
    return ok;
}

const XL6_ForeignViewDescriptorV1 xl6WorkAgentPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.agent", .watchAlignment = 1,
    .callBytes = sizeof(XL6WorkAgentScope), .callAlignment = _Alignof(XL6WorkAgentScope),
    .Busy = agentBusy, .RequestClose = requestAgentClose,
    .CallBegin = beginAgent, .CallEnd = endAgent, .TraceRaw = traceAgent,
    .Destroy = destroyAgent, .DestroyUnadopted = destroyAgent,
    /* Destruction never touches the borrowed writer. It must still work
     * after an explicit Session.close() made method entry fail. */
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE
};

const XL6_ForeignViewDescriptorV1 xl6WorkAgentConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.agent-config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

typedef struct AgentInputs {
    uint8_t writerScope;
    XL6_ForeignViewCallV1 call;
    XL6_NativeHandleAccessV1 access;
    XL6WorkAgent* agent;
} AgentInputs;

static bool prepareAgent(AgentInputs* inputs, XL6_ForeignView* session, XL6XllmClient* client, xvalue* token)
{
    if (!xl6ForeignViewCallBeginV1(session, &inputs->call,
                                    &inputs->writerScope, sizeof(inputs->writerScope))) return false;
    if (token) {
        xvalue* handle = xrtValueObjectGet(token, XRT_STR_LITERAL("handle"));
        if (!xl6NativeHandleAccessBeginV1(handle, xl6CancellationTokenHandlePolicyV1Get(),
                                         XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &inputs->access)) {
            (void)xl6ForeignViewCallEndV1(&inputs->call);
            return false;
        }
    }
    XL6WorkAgent* agent = xrtCalloc(1, sizeof(*agent));
    if (agent && (agent->session = xl6ForeignViewRetainV1(session)) &&
        (!client || xl6XllmRetainClient(client))) {
        agent->client = client;
        inputs->agent = agent;
        return true;
    }
    xl6WorkDropAgent(agent);
    if (token) (void)xl6NativeHandleAccessEndV1(&inputs->access);
    (void)xl6ForeignViewCallEndV1(&inputs->call);
    return false;
}

static int publishAgent(AgentInputs* inputs, xvalue* token, XL6WorkAgent** output)
{
    bool ok = !token || xl6NativeHandleAccessEndV1(&inputs->access);
    if (!xl6ForeignViewCallEndV1(&inputs->call)) ok = false;
    if (ok && inputs->agent->native) *output = inputs->agent;
    else xl6WorkDropAgent(inputs->agent);
    return ok ? 0 : -1;
}

/* Construction may invoke a session hook. Place borrowed pointers in a
 * stack record to keep the caller's configuration reusable in that hook. */
int xl6WorkAgentCreateBound(xwork_runtime* runtime, xwork_agent_definition* def,
                            const xwork_agent_options* options, XL6_ForeignView* session,
                            xwork_error* issue, const XL6WorkAgentPaths* paths,
                            XL6XllmClient* client, xwork_artifact_store* store,
                            xvalue* token, XL6WorkAgent** output)
{
    *output = NULL;
    AgentInputs inputs = {0};
    if (!prepareAgent(&inputs, session, client, token)) return -1;
    xwork_agent_options local = *options;
    local.pSession = inputs.call.raw;
    local.pClient = client ? client->native : NULL;
    local.pCancel = token ? inputs.access.raw : NULL;
    local.pArtifactStore = store;
    local.sWorkspaceRoot = paths->workspace;
    local.sSessionPath = paths->sessionPath;
    local.sArtifactDirectory = paths->artifacts;
    inputs.agent->native = xworkAgentCreateWithRuntime(runtime, def, &local, issue);
    return publishAgent(&inputs, token, output);
}

int xl6WorkAgentCreate(const xwork_agent_config* config, XL6_ForeignView* session,
                       xwork_error* issue, const XL6WorkAgentText* text,
                       XL6XllmClient* client, xwork_artifact_store* store,
                       xvalue* token, XL6WorkAgent** output)
{
    *output = NULL;
    AgentInputs inputs = {0};
    if (!prepareAgent(&inputs, session, client, token)) return -1;
    xwork_agent_config local = *config;
    local.pSession = inputs.call.raw;
    local.pClient = client ? client->native : NULL;
    local.pCancel = token ? inputs.access.raw : NULL;
    local.pArtifactStore = store;
    local.sWorkspaceRoot = text->workspace;
    local.sSystemPrompt = text->prompt;
    local.sSessionPath = text->sessionPath;
    local.sArtifactDirectory = text->artifacts;
    local.sModel = text->model;
    local.sReasoningEffort = text->effort;
    inputs.agent->native = xworkAgentCreate(&local, issue);
    return publishAgent(&inputs, token, output);
}

/* The agent config and the runtime options have the same callback fields.
 * Do not install empty callbacks. In particular NULL must keep XWORK's own
 * approval mode and its no-hook fast path. */
#define XL6_WORK_BIND_CALLBACKS(local, observer) do { \
    (local).OnEvent = (observer)->callbacks.observe ? observeEvent : NULL; \
    (local).pEventUserData = (observer); \
    (local).OnPermission = (observer)->callbacks.permission ? checkPermission : NULL; \
    (local).pPermissionUserData = (observer); \
    (local).OnApproval = (observer)->callbacks.approval ? approveTool : NULL; \
    (local).pApprovalUserData = (observer); \
    (local).OnHook = (observer)->callbacks.hook ? toolHook : NULL; \
    (local).pHookUserData = (observer); \
    (local).OnAcquireModel = (observer)->callbacks.model ? acquireModel : NULL; \
    (local).pModelUserData = (observer); \
    (local).OnExtension = (observer)->callbacks.extension ? agentExtension : NULL; \
    (local).pExtensionUserData = (observer); \
    (local).pOwnerUserData = (observer); \
    (local).OnOwnerRetain = retainObserver; \
    (local).OnOwnerRelease = releaseObserver; \
} while (0)

int xl6WorkAgentWithCallbacks(const xwork_agent_config* config, XL6_ForeignView* session, xwork_error* issue,
                              XL6WorkObserver* observer, const XL6WorkAgentText* text, XL6XllmClient* client,
                              xwork_artifact_store* store, xvalue* token, XL6WorkAgent** output)
{
    *output = NULL;
    if (!attachObserver(observer)) return -1;
    xwork_agent_config local = *config;
    XL6_WORK_BIND_CALLBACKS(local, observer);
    int status = xl6WorkAgentCreate(&local, session, issue, text, client, store, token, output);
    if (*output) (*output)->observer = observer;
    else detachObserver(observer);
    return status;
}

int xl6WorkBoundWithCallbacks(xwork_runtime* runtime, xwork_agent_definition* def,
                              const xwork_agent_options* options, XL6_ForeignView* session, xwork_error* issue,
                              XL6WorkObserver* observer, const XL6WorkAgentPaths* paths, XL6XllmClient* client,
                              xwork_artifact_store* store, xvalue* token, XL6WorkAgent** output)
{
    *output = NULL;
    if (!attachObserver(observer)) return -1;
    xwork_agent_options local = *options;
    XL6_WORK_BIND_CALLBACKS(local, observer);
    int status = xl6WorkAgentCreateBound(runtime, def, &local, session, issue,
                                         paths, client, store, token, output);
    if (*output) (*output)->observer = observer;
    else detachObserver(observer);
    return status;
}

#undef XL6_WORK_BIND_CALLBACKS

int xl6WorkObserveAgent(const xwork_agent_config* config, XL6_ForeignView* session, xwork_error* issue,
                        XL6WorkObserve callback, void* user, const XL6SessionCallbackOwner* owner,
                        const XL6WorkAgentText* text, XL6XllmClient* client, xwork_artifact_store* store,
                        xvalue* token, XL6WorkAgent** output)
{
    *output = NULL;
    XL6WorkObserver* observer = newObserver(callback, user, owner);
    if (!observer) return -1;
    int status = xl6WorkAgentWithCallbacks(config, session, issue, observer, text, client, store, token, output);
    detachObserver(observer);
    return status;
}

int xl6WorkObserveBoundAgent(xwork_runtime* runtime, xwork_agent_definition* def,
                             const xwork_agent_options* options, XL6_ForeignView* session, xwork_error* issue,
                             XL6WorkObserve callback, void* user, const XL6SessionCallbackOwner* owner,
                             const XL6WorkAgentPaths* paths, XL6XllmClient* client, xwork_artifact_store* store,
                             xvalue* token, XL6WorkAgent** output)
{
    *output = NULL;
    XL6WorkObserver* observer = newObserver(callback, user, owner);
    if (!observer) return -1;
    int status = xl6WorkBoundWithCallbacks(runtime, def, options, session, issue, observer,
                                            paths, client, store, token, output);
    detachObserver(observer);
    return status;
}

static bool destroyToolInfo(void* raw)
{
    xl6WorkDropToolInfo(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkToolInfoPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.tool-info", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyToolInfo, .DestroyUnadopted = destroyToolInfo
};

const XL6_ForeignViewDescriptorV1 xl6WorkToolConcurrencyPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.tool-concurrency", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static bool destroyBatchPlan(void* raw)
{
    xworkToolBatchPlanRelease(raw);
    return true;
}

static bool destroyBatchItem(void* raw)
{
    xl6WorkDropBatchItem(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkBatchPlanPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.batch-plan", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyBatchPlan, .DestroyUnadopted = destroyBatchPlan
};

const XL6_ForeignViewDescriptorV1 xl6WorkBatchItemPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.batch-item", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyBatchItem, .DestroyUnadopted = destroyBatchItem
};

static bool destroySubagentConfig(void* raw)
{
    xl6WorkDropSubagentConfig(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkSubagentConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.subagent-config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySubagentConfig, .DestroyUnadopted = destroySubagentConfig
};

static bool destroySubagentType(void* raw)
{
    xl6WorkDropSubagentType(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkSubagentTypePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.subagent-type", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySubagentType, .DestroyUnadopted = destroySubagentType
};

static bool destroySubagentInfo(void* raw)
{
    xl6WorkDropSubagentInfo(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkSubagentInfoPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.subagent-info", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySubagentInfo, .DestroyUnadopted = destroySubagentInfo
};

static bool destroySubagentList(void* raw)
{
    xl6WorkDropSubagentList(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkSubagentListPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.subagent-list", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySubagentList, .DestroyUnadopted = destroySubagentList
};

static bool destroySubagentCatalog(void* raw)
{
    xworkSubagentCatalogRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkSubagentCatalogPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.subagent-catalog", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySubagentCatalog, .DestroyUnadopted = destroySubagentCatalog
};

static bool destroyRecoveryInfo(void* raw)
{
    xl6WorkDropRecoveryInfo(raw);
    xrtFree(raw);
    return true;
}

static bool destroyRecoverySnapshot(void* raw)
{
    xworkRecoverySnapshotRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkRecoveryInfoPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.recovery-info", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRecoveryInfo, .DestroyUnadopted = destroyRecoveryInfo
};

const XL6_ForeignViewDescriptorV1 xl6WorkRecoverySnapshotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.recovery-snapshot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRecoverySnapshot, .DestroyUnadopted = destroyRecoverySnapshot
};

static bool destroyRunResult(void* raw)
{
    xworkRunResultUnit(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkRunResultPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.run-result", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRunResult, .DestroyUnadopted = destroyRunResult
};

static bool destroyResumeOptions(void* raw)
{
    xl6WorkDropResumeOptions(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkResumeOptionsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.resume-options", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyResumeOptions, .DestroyUnadopted = destroyResumeOptions
};

const XL6_ForeignViewDescriptorV1 xl6WorkRecoveryDecisionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.recovery-decision", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

const XL6_ForeignViewDescriptorV1 xl6WorkReadOnlySubagentConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.read-only-subagent-config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static bool destroyTaskNotices(void* raw)
{
    xl6WorkDropNotices(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkTaskNoticesPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.task-notices", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyTaskNotices, .DestroyUnadopted = destroyTaskNotices
};

static bool destroyArtifactInfo(void* raw)
{
    xl6WorkDropArtifactInfo(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkArtifactInfoPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.artifact-info", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyArtifactInfo, .DestroyUnadopted = destroyArtifactInfo
};

static bool destroyArtifactChunk(void* raw)
{
    xworkArtifactChunkUnit(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkArtifactChunkPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.artifact-chunk", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyArtifactChunk, .DestroyUnadopted = destroyArtifactChunk
};

static bool destroyMcpServerConfig(void* raw)
{
    xl6WorkDropMcpServerConfig(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkMcpServerConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.mcp-server-config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyMcpServerConfig, .DestroyUnadopted = destroyMcpServerConfig
};

static bool destroyMcpServers(void* raw)
{
    xl6WorkDropMcpServers(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkMcpServersPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.mcp-servers", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyMcpServers, .DestroyUnadopted = destroyMcpServers
};

const XL6_ForeignViewDescriptorV1 xl6WorkMcpSelectionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.mcp-selection", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

bool xl6WorkRestoreMcp(XL6WorkAgent* agent, const xwork_mcp_selection* row, xwork_tool_effects allowed,
                       size_t limit, uint64_t deadline, xvalue* token, xwork_error* issue)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (token) {
        xvalue* handle = xrtValueObjectGet(token, XRT_STR_LITERAL("handle"));
        if (!xl6NativeHandleAccessBeginV1(handle, xl6CancellationTokenHandlePolicyV1Get(),
                XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return false;
    }
    /* Rediscovery can invoke the authorization provider. Keep the original
     * selection stable if that callback reuses the caller's row. */
    const xwork_mcp_selection expected = *row;
    bool ok = xworkAgentRestoreMcpTool(agent->native, &expected, allowed, limit, access.raw, deadline, issue);
    if (token && !xl6NativeHandleAccessEndV1(&access)) return false;
    return ok;
}

static bool destroyMcpServerInfo(void* raw)
{
    xl6WorkDropMcpServerInfo(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkMcpServerInfoPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.mcp-server-info", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyMcpServerInfo, .DestroyUnadopted = destroyMcpServerInfo
};

static bool destroyMcpJson(void* raw)
{
    xl6WorkDropMcpJson(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkMcpJsonPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.mcp-json", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyMcpJson, .DestroyUnadopted = destroyMcpJson
};

static bool destroyMcpStdioConfig(void* raw)
{
    xl6WorkDropMcpStdioConfig(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkMcpStdioConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.mcp-stdio-config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyMcpStdioConfig, .DestroyUnadopted = destroyMcpStdioConfig
};

static bool destroyMcpInfo(void* raw)
{
    xl6WorkDropMcpInfo(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkMcpInfoPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.mcp-info", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyMcpInfo, .DestroyUnadopted = destroyMcpInfo
};

static bool destroyMcpClient(void* raw)
{
    xl6WorkDropMcpClient(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkMcpClientPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.mcp-client", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyMcpClient, .DestroyUnadopted = destroyMcpClient
};

const XL6_ForeignViewDescriptorV1 xl6WorkRunConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.run-config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

const XL6_ForeignViewDescriptorV1 xl6WorkRunInfoPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.run-info", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static void finishWorkerLoan(XL6WorkRun* run)
{
    if (!run->writer) return;
    xl6SessionEndWorker(run->writer);
    if (run->agent->client) --run->agent->client->workerReaders;
    run->writer = NULL;
}

static bool destroyRun(void* raw)
{
    XL6WorkRun* run = raw;
    /* Cancels and joins before returning the single-writer session. */
    xworkRunDestroy(run->native);
    finishWorkerLoan(run);
    --run->agent->dependents;
    bool ok = xl6ForeignViewReleaseV1(run->owner);
    xrtFree(run);
    return ok;
}

void xl6WorkDropRun(XL6WorkRun* run)
{
    if (run) (void)destroyRun(run);
}

static bool traceRun(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    return visit(xl6ForeignViewOwnershipV1(((const XL6WorkRun*)raw)->owner), context);
}

static bool runBusy(const void* raw) { return ((const XL6WorkRun*)raw)->writer != NULL; }

const XL6_ForeignViewDescriptorV1 xl6WorkRunPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.run", .watchAlignment = 1, .callAlignment = 1,
    .TraceRaw = traceRun, .Busy = runBusy,
    .Destroy = destroyRun, .DestroyUnadopted = destroyRun
};

int xl6WorkCreateRun(XL6_ForeignView* owner, const xwork_run_config* config, xwork_error* issue,
                     const char* prompt, const xllm_message* message, const XL6WorkResumeOptions* options,
                     XL6WorkRun** output)
{
    *output = NULL;
    XL6WorkAgentScope scope = {0};
    XL6_ForeignViewCallV1 call = {0};
    if (!xl6ForeignViewCallBeginV1(owner, &call, &scope, sizeof(scope))) return -1;
    XL6WorkAgent* agent = call.raw;
    xwork_run_config local = *config;
    local.sPrompt = prompt;
    local.pResumeOptions = options ? &options->value : NULL;
    xwork_run* native = message ? xworkRunCreateWithUserMessage(agent->native, &local, message, issue)
                                : xworkRunCreate(agent->native, &local, issue);
    XL6WorkRun* run = NULL;
    int status = 0;
    if (native) {
        run = xrtCalloc(1, sizeof(*run));
        if (!run || agent->dependents == SIZE_MAX || !(run->owner = xl6ForeignViewRetainV1(owner))) {
            xworkRunDestroy(native);
            xrtFree(run);
            run = NULL;
            status = -1;
        } else {
            ++agent->dependents;
            run->native = native;
            run->agent = agent;
        }
    }
    if (!xl6ForeignViewCallEndV1(&call)) {
        xl6WorkDropRun(run);
        return -1;
    }
    *output = run;
    return status;
}

static bool workerClientAllowed(const XL6XllmClient* client)
{
    return !client || (!client->hooks && !client->exchange.Hold && !client->active &&
                       client->workerReaders < SIZE_MAX);
}

bool xl6WorkStartRun(XL6WorkRun* run, xwork_error* issue)
{
    if (run->writer) return xworkRunStart(run->native, issue);
    XL6WorkAgentScope scope = {0};
    XL6_ForeignViewCallV1 call = {0};
    if (!xl6ForeignViewCallBeginV1(run->owner, &call, &scope, sizeof(scope))) return false;
    xllm_session* writer = scope.writer.raw;
    XL6XllmClient* client = run->agent->client;
    xllm_session_state state = xllmSessionGetState(writer);
    bool ok = false;
    /* No foreign-thread callback entry. Stable data owned by hooks or
     * an active compaction must not be mutated by the worker either. */
    if (run->agent->observer || run->agent->active > 1 || !workerClientAllowed(client) ||
        state == XLLM_SESSION_STATE_MODEL_IN_FLIGHT || state >= XLLM_SESSION_STATE_COMPACTION_PREPARED ||
        !xl6SessionBeginWorker(writer)) {
        xworkErrorInit(issue);
        issue->eCode = XWORK_ERROR_POLICY;
        strcpy(issue->sMessage, "asynchronous runs require an idle writer without language callbacks");
    } else {
        run->writer = writer;
        if (client) ++client->workerReaders;
        ok = xworkRunStart(run->native, issue);
        if (!ok) finishWorkerLoan(run);
    }
    return xl6ForeignViewCallEndV1(&call) && ok;
}

bool xl6WorkGetRunInfo(XL6WorkRun* run, xwork_run_info* info)
{
    if (!xworkRunGetInfo(run->native, info)) return false;
    if (info->eState != XWORK_RUN_CREATED && info->eState != XWORK_RUN_RUNNING)
        finishWorkerLoan(run);
    return true;
}

xwork_result xl6WorkWaitRun(XL6WorkRun* run, uint64_t deadline, xwork_run_result* result, xwork_error* issue)
{
    xwork_run_result next = {0};
    xwork_result status = xworkRunWait(run->native, deadline, &next, issue);
    if (run->writer) {
        /* A wait timeout is not necessarily the end of the operation. */
        xwork_run_info info;
        xworkRunInfoInit(&info);
        (void)xl6WorkGetRunInfo(run, &info);
    }
    return xl6WorkFinishRun(result, &next, status);
}

static bool destroyExecutor(void* raw)
{
    XL6WorkExecutor* executor = raw;
    xworkExecutorUnbind(&executor->native);
    --executor->agent->dependents;
    bool ok = xl6ForeignViewReleaseV1(executor->owner);
    xrtFree(executor);
    return ok;
}

void xl6WorkDropExecutor(XL6WorkExecutor* executor)
{
    if (executor) (void)destroyExecutor(executor);
}

static bool traceExecutor(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    return visit(xl6ForeignViewOwnershipV1(((const XL6WorkExecutor*)raw)->owner), context);
}

const XL6_ForeignViewDescriptorV1 xl6WorkExecutorPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.executor", .watchAlignment = 1, .callAlignment = 1,
    .TraceRaw = traceExecutor,
    .Destroy = destroyExecutor, .DestroyUnadopted = destroyExecutor
};

int xl6WorkBindExecutor(XL6_ForeignView* owner, xwork_error* issue, XL6WorkExecutor** output)
{
    *output = NULL;
    XL6WorkAgentScope scope = {0};
    XL6_ForeignViewCallV1 call = {0};
    if (!xl6ForeignViewCallBeginV1(owner, &call, &scope, sizeof(scope))) return -1;
    XL6WorkAgent* agent = call.raw;
    int status = 0;
    XL6WorkExecutor* executor = xrtCalloc(1, sizeof(*executor));
    if (!executor || agent->dependents == SIZE_MAX || !(executor->owner = xl6ForeignViewRetainV1(owner))) {
        xrtFree(executor);
        executor = NULL;
        status = -1;
    } else if (!xworkExecutorBind(&executor->native, agent->native, issue)) {
        (void)xl6ForeignViewReleaseV1(executor->owner);
        xrtFree(executor);
        executor = NULL;
    } else {
        ++agent->dependents;
        executor->agent = agent;
    }
    if (!xl6ForeignViewCallEndV1(&call)) {
        xl6WorkDropExecutor(executor);
        return -1;
    }
    *output = executor;
    return status;
}

/* The executor's tool schema is a borrowed cache that changes with the
 * registry. Copy once into an empty request before releasing the agent. */
bool xl6WorkExecutorCopyTools(XL6WorkExecutor* executor, xllm_request* request, xwork_error* issue)
{
    if (request->pTools || request->pbToolBorrowed || request->iToolCount) return false;
    XL6WorkAgentScope scope = {0};
    XL6_ForeignViewCallV1 call = {0};
    if (!xl6ForeignViewCallBeginV1(executor->owner, &call, &scope, sizeof(scope))) return false;
    bool ok = xworkAgentRunBegin(executor->agent->native, issue);
    if (ok) {
        xllm_request view, copy;
        xllmRequestInit(&view);
        xllmRequestInit(&copy);
        ok = executor->native.pListTools(executor->native.pUserData, &view);
        for (size_t i = 0; ok && i < view.iToolCount; ++i) {
            const xllm_tool* tool = view.pTools + i;
            ok = xllmRequestAddTool(&copy, tool->sName, tool->sDescription, tool->sParametersJson, tool->bStrict);
        }
        xllmRequestUnit(&view);
        if (ok) {
            request->pTools = copy.pTools;
            request->iToolCount = copy.iToolCount;
            request->iToolCap = copy.iToolCap;
            request->pbToolBorrowed = copy.pbToolBorrowed;
            copy.pTools = NULL;
            copy.pbToolBorrowed = NULL;
            copy.iToolCount = copy.iToolCap = 0;
        }
        xllmRequestUnit(&copy);
        xworkAgentRunEnd(executor->agent->native);
    }
    return xl6ForeignViewCallEndV1(&call) && ok;
}

/* The executor owns the rolling result. Public getters copy strings and
 * bytes while the handle is pinned. Never retain a failed call's output. */
bool xl6WorkExecutorExecute(XL6WorkExecutor* executor, const char* id, const char* name,
                            const char* arguments, uint64_t turn, xwork_error* issue,
                            uint64_t round, uint64_t deadline)
{
    XL6WorkAgentScope scope = {0};
    XL6_ForeignViewCallV1 call = {0};
    if (!xl6ForeignViewCallBeginV1(executor->owner, &call, &scope, sizeof(scope))) return false;
    bool ok = xworkAgentRunBegin(executor->agent->native, issue);
    if (ok) {
        xwork_executor_ctx context = {0};
        context.uTurn = turn;
        context.uRound = round;
        context.uDeadline = deadline;
        xllm_tool_call tool = {(char*)id, (char*)name, (char*)arguments};
        memset(&executor->last, 0, sizeof(executor->last));
        ok = executor->native.pExecute(executor->native.pUserData, &tool, &context, &executor->last);
        if (!ok) memset(&executor->last, 0, sizeof(executor->last));
        xworkAgentRunEnd(executor->agent->native);
    }
    return xl6ForeignViewCallEndV1(&call) && ok;
}

/* Catalogs, snapshots and definition lists can outlive the language handle.
 * They only own atomic references to the C shell. The language callback is
 * traced once by ToolHandler and is disconnected when that handle closes. */
static bool retainReference(xatomic32* references)
{
    uint32 count = xrtAtomic32Load(references, XMEMORY_RELAXED);
    while (count && count < UINT32_MAX) {
        if (xrtAtomic32CompareExchange(references, &count, count + 1,
                                       XMEMORY_RELAXED, XMEMORY_RELAXED)) return true;
    }
    return false;
}

static bool retainHandler(void* raw)
{
    return retainReference(&((XL6WorkHandler*)raw)->references);
}

static void releaseHandler(void* raw)
{
    XL6WorkHandler* handler = raw;
    if (xrtAtomic32FetchSub(&handler->references, 1, XMEMORY_SEQ_CST) == 1) xrtFree(handler);
}

static bool traceHandler(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6WorkHandler* handler = raw;
    return !handler->owner.reference.Data || visit(handler->owner.reference, context);
}

void xl6WorkDropHandler(XL6WorkHandler* handler)
{
    if (!handler) return;
    XL6SessionCallbackOwner owner = handler->owner;
    handler->callbacks = (XL6WorkCallbacks){0};
    handler->owner = (XL6SessionCallbackOwner){0};
    if (owner.reference.Data) (void)owner.Drop(owner.reference.Data);
    releaseHandler(handler);
}

static bool destroyHandler(void* raw)
{
    xl6WorkDropHandler(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkHandlerPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.tool-handler", .watchAlignment = 1, .callAlignment = 1,
    .TraceRaw = traceHandler, .Destroy = destroyHandler, .DestroyUnadopted = destroyHandler
};

int xl6WorkNewHandler(const XL6WorkCallbacks* callbacks, const XL6SessionCallbackOwner* owner, XL6WorkHandler** output)
{
    *output = NULL;
    if (!callbacks || !callbacks->execute || !callbacks->user || !owner ||
        !owner->reference.Data || !owner->Hold || !owner->Drop) return -1;
    XL6WorkHandler* handler = xrtCalloc(1, sizeof(*handler));
    if (!handler) return -1;
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(handler);
        return -1;
    }
    xrtAtomic32Init(&handler->references, 1);
    handler->thread = xrtThreadCurrentId();
    handler->owner = *owner;
    handler->callbacks = *callbacks;
    *output = handler;
    return 0;
}

static xwork_result handlerError(xwork_error* issue, const char* message)
{
    if (issue) {
        xworkErrorInit(issue);
        issue->eCode = XWORK_ERROR_POLICY;
        memcpy(issue->sMessage, message, strlen(message) + 1);
    }
    return XWORK_RESULT_ERROR;
}

static xwork_result invokeHandler(XL6WorkHandler* handler, const xwork_tool_context* context,
                                  const char* arguments, xwork_tool_result_writer* result,
                                  xwork_permission_resource_writer* resources, xwork_error* issue)
{
    /* Check the immutable thread id before touching owner-thread state.
     * A nested close may disconnect the handler during either callback. */
    if (handler->thread != xrtThreadCurrentId())
        return handlerError(issue, "xlang tools require the creator thread");
    XL6SessionCallbackOwner owner = handler->owner;
    XL6WorkCallbacks callbacks = handler->callbacks;
    if (!owner.reference.Data || !owner.Hold(owner.reference.Data))
        return handlerError(issue, "xlang tool handler is closed");
    XL6WorkInvocation call = {context, arguments};
    XL6WorkResultWriter writer = {result, context};
    int status = result ? callbacks.execute(&call, &writer, callbacks.user)
                        : callbacks.describe(&call, resources, callbacks.user);
    (void)owner.Drop(owner.reference.Data);
    if (status > XWORK_RESULT_OK || status < XWORK_RESULT_TIMEOUT)
        return handlerError(issue, "invalid xlang tool result");
    return (xwork_result)status;
}

static xwork_result executeHandler(void* raw, const xwork_tool_context* context, const char* arguments,
                                   xwork_tool_result_writer* writer, xwork_error* issue)
{
    return invokeHandler(raw, context, arguments, writer, NULL, issue);
}

static xwork_result describeHandler(void* raw, const xwork_tool_context* context, const char* arguments,
                                    xwork_permission_resource_writer* writer, xwork_error* issue)
{
    return invokeHandler(raw, context, arguments, NULL, writer, issue);
}

static xwork_tool_definition makeDefinition(XL6WorkHandler* handler, const XL6WorkToolText* text)
{
    xwork_tool_definition def = {0};
    def.sName = text->name;
    def.sDescription = text->description;
    def.sParametersJson = text->parameters;
    def.sSource = text->source;
    def.sSerialGroup = text->serialGroup;
    def.uEffects = handler->effects;
    def.bStrict = handler->strict;
    def.iMaxResultBytes = handler->maxResultBytes;
    def.pUserData = handler;
    def.OnExecuteV2 = executeHandler;
    if (handler->callbacks.describe) def.OnDescribePermissions = describeHandler;
    def.OnOwnerRetain = retainHandler;
    def.OnOwnerRelease = releaseHandler;
    return def;
}

bool xl6WorkRegisterRuntime(xwork_runtime* runtime, XL6WorkHandler* handler, xwork_error* issue, const XL6WorkToolText* text)
{
    xwork_tool_definition def = makeDefinition(handler, text);
    return xworkRuntimeRegisterTool(runtime, &def, issue);
}

bool xl6WorkRegisterAgent(XL6WorkAgent* agent, XL6WorkHandler* handler, xwork_error* issue, const XL6WorkToolText* text)
{
    xwork_tool_definition def = makeDefinition(handler, text);
    return xworkAgentRegisterTool(agent->native, &def, issue);
}

const XL6_ForeignViewDescriptorV1 xl6WorkRequestTokenPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.request-token", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

void xl6WorkDropDefinitions(XL6WorkDefinitions* list)
{
    for (size_t i = 0; i < list->count; ++i) {
        xrtFree((void*)list->items[i].sName);
        releaseHandler(list->items[i].pUserData);
    }
    xrtFree(list->items);
}

static bool destroyDefinitions(void* raw)
{
    xl6WorkDropDefinitions(raw);
    return freeRecord(raw);
}

const XL6_ForeignViewDescriptorV1 xl6WorkDefinitionsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.tool-definitions", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyDefinitions, .DestroyUnadopted = destroyDefinitions
};

bool xl6WorkAddDefinition(XL6WorkDefinitions* list, XL6WorkHandler* handler, const XL6WorkToolText* text)
{
    if (list->count == list->capacity) {
        size_t next = list->capacity ? list->capacity * 2 : 4;
        if (next <= list->capacity || next > SIZE_MAX / sizeof(*list->items)) return false;
        xwork_tool_definition* items = xrtRealloc(list->items, next * sizeof(*items));
        if (!items) return false;
        list->items = items;
        list->capacity = next;
    }
    const char* fields[] = {text->name, text->description, text->parameters, text->serialGroup};
    void* block;
    if (!text->name || !xl6WorkMcpStrings(fields, 4, 0, &block)) return false;
    if (!retainHandler(handler)) { xrtFree(block); return false; }
    char* cursor = block;
    xwork_tool_definition def = makeDefinition(handler, text);
    def.sName = xl6WorkMcpCopy(&cursor, text->name);
    def.sDescription = xl6WorkMcpCopy(&cursor, text->description);
    def.sParametersJson = xl6WorkMcpCopy(&cursor, text->parameters);
    def.sSource = NULL;
    def.sSerialGroup = xl6WorkMcpCopy(&cursor, text->serialGroup);
    list->items[list->count++] = def;
    return true;
}

static bool activeDefinitions(XL6WorkDefinitions* list, xwork_error* issue)
{
    for (size_t i = 0; i < list->count; ++i) {
        XL6WorkHandler* handler = list->items[i].pUserData;
        if (handler->thread != xrtThreadCurrentId() || !handler->callbacks.execute) {
            handlerError(issue, "inactive xlang tool definition");
            return false;
        }
    }
    return true;
}

XL6WorkRemoval xl6WorkReplaceRuntime(xwork_runtime* runtime, const char* source, XL6WorkDefinitions* list,
                                     xwork_error* issue)
{
    XL6WorkRemoval result = {0};
    if (activeDefinitions(list, issue))
        result.ok = xworkRuntimeReplaceToolsBySource(runtime, source, list->items, list->count, &result.removed, issue);
    return result;
}

XL6WorkRemoval xl6WorkReplaceAgent(XL6WorkAgent* agent, const char* source, XL6WorkDefinitions* list, xwork_error* issue)
{
    XL6WorkRemoval result = {0};
    if (activeDefinitions(list, issue))
        result.ok = xworkAgentReplaceToolsBySource(agent->native, source, list->items, list->count, &result.removed, issue);
    return result;
}

int xl6WorkNewProcessOwner(uint32_t limit, XL6WorkProcessOwner** output)
{
    XL6WorkProcessOwner* owner = xrtCalloc(1, sizeof(*owner));
    *output = owner;
    if (!owner) return -1;
    xrtAtomic32Init(&owner->references, 1);
    xrtAtomic32Init(&owner->active, 0);
    xrtAtomic64Init(&owner->acquired, 0);
    xrtAtomic64Init(&owner->released, 0);
    owner->limit = limit;
    return 0;
}

void xl6WorkDropProcessOwner(XL6WorkProcessOwner* owner)
{
    if (owner && xrtAtomic32FetchSub(&owner->references, 1, XMEMORY_SEQ_CST) == 1) xrtFree(owner);
}

static bool acquireProcess(void* raw, void** lease)
{
    XL6WorkProcessOwner* owner = raw;
    *lease = NULL;
    if (!retainReference(&owner->references)) return false;
    uint32 active = xl6WorkProcessActive(owner);
    while (active < owner->limit) {
        if (xrtAtomic32CompareExchange(&owner->active, &active, active + 1, XMEMORY_SEQ_CST, XMEMORY_SEQ_CST)) {
            (void)xrtAtomic64FetchAdd(&owner->acquired, 1, XMEMORY_SEQ_CST);
            *lease = raw;
            return true;
        }
    }
    xl6WorkDropProcessOwner(owner);
    /* Successful capture setup probes an optional root-relative path.
     * The provider clears this miss before launch, but not on denial. */
    const xerror* error = xrtGetError();
    if (error && xrtErrorKind(error) == XERR_NOT_FOUND &&
        xrtErrorDomain(error) && !strcmp(xrtErrorDomain(error), "xrt.root") &&
        xrtErrorOperation(error) && !strcmp(xrtErrorOperation(error), "stat")) xrtClearError();
    return false;
}

static void releaseProcess(void* raw, void* lease)
{
    XL6WorkProcessOwner* owner = lease;
    (void)raw;
    (void)xrtAtomic32FetchSub(&owner->active, 1, XMEMORY_SEQ_CST);
    (void)xrtAtomic64FetchAdd(&owner->released, 1, XMEMORY_SEQ_CST);
    xl6WorkDropProcessOwner(owner);
}

static bool destroyProcessOwner(void* raw)
{
    xl6WorkDropProcessOwner(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkProcessOwnerPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.process-owner", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyProcessOwner, .DestroyUnadopted = destroyProcessOwner
};

bool xl6WorkSetProcessOwner(XL6WorkAgent* agent, XL6WorkProcessOwner* owner, xwork_error* issue)
{
    if (owner && !retainReference(&owner->references)) {
        handlerError(issue, "too many process owner references");
        return false;
    }
    if (!xworkAgentSetProcessOwner(agent->native, owner ? acquireProcess : NULL,
                                   owner ? releaseProcess : NULL, owner, issue)) {
        xl6WorkDropProcessOwner(owner);
        return false;
    }
    xl6WorkDropProcessOwner(agent->processOwner);
    agent->processOwner = owner;
    return true;
}

/* The HTTP transport reads the two native provider fields outside the
 * setter lock, including on worker threads. Install an immutable pair
 * before publishing the runtime. The registry contains only live bindings,
 * each retaining its runtime so a recycled address cannot match a stale row.
 * Never run a callback or perform a retain/drop while holding the lock. */
struct XL6WorkAuthorization {
    xwork_runtime* runtime;
    uint64_t thread;
    XL6WorkAuthorize callback;
    void* user;
    XL6SessionCallbackOwner owner;
    XL6WorkAuthorization* next;
};

static xatomic32 authLock = XRT_ATOMIC32_INIT(0);
static XL6WorkAuthorization* providers;

static XL6WorkAuthorization** lockProvider(xwork_runtime* runtime)
{
    while (xrtAtomic32Exchange(&authLock, 1, XMEMORY_SEQ_CST)) xrtThreadYield();
    XL6WorkAuthorization** cursor = &providers;
    while (*cursor && (*cursor)->runtime != runtime) cursor = &(*cursor)->next;
    return cursor;
}

static void unlockProvider(void)
{
    xrtAtomic32Store(&authLock, 0, XMEMORY_SEQ_CST);
}

static bool authorizeMcp(void* raw, const char* server, const char* endpoint, bool refresh, xcancel* cancel,
                          uint64_t deadline, char* header, size_t capacity, xwork_error* issue)
{
    if (!header || !capacity) return false;
    header[0] = 0;
    const uint64_t thread = xrtThreadCurrentId();
    XL6WorkAuthorization* provider = *lockProvider(raw);
    if (!provider) {
        unlockProvider();
        return true;
    }
    if (thread != provider->thread) {
        unlockProvider();
        handlerError(issue, "MCP authorization requires the creator thread");
        return false;
    }
    /* Only the creator thread can destroy or replace its own language
     * binding. Hold the closure across a reentrant close. */
    XL6SessionCallbackOwner owner = provider->owner;
    XL6WorkAuthorize callback = provider->callback;
    void* user = provider->user;
    unlockProvider();
    if (!owner.Hold(owner.reference.Data)) {
        handlerError(issue, "MCP authorization is unavailable");
        return false;
    }
    XL6WorkAuthorizationRequest request = {server, endpoint, refresh, cancel, deadline, header, capacity, false};
    bool ok = callback(&request, user);
    (void)owner.Drop(owner.reference.Data);
    if (!ok || request.invalid) {
        xrtSecureZero(header, capacity);
        handlerError(issue, "MCP authorization rejected");
        return false;
    }
    return true;
}

int xl6WorkOpen(const xwork_runtime_config* limits, xwork_error* issue, xwork_runtime** output)
{
    *output = xworkRuntimeCreate(limits, issue);
    if (*output && !xworkRuntimeSetMcpAuthorizationProvider(*output, authorizeMcp, *output)) {
        xworkRuntimeRelease(*output);
        *output = NULL;
        handlerError(issue, "failed to initialize MCP authorization");
    }
    return 0;
}

bool xl6WorkWriteAuthorization(XL6WorkAuthorizationRequest* request, xstrview header)
{
    if (request->invalid || header.Size >= request->capacity || (header.Size && !header.Data)) {
        request->invalid = true;
        return false;
    }
    for (size_t i = 0; i < header.Size; ++i) {
        unsigned char byte = (unsigned char)header.Data[i];
        if (byte < 32 || byte == 127) {
            request->invalid = true;
            return false;
        }
    }
    xrtSecureZero(request->header, request->capacity);
    if (header.Size) memcpy(request->header, header.Data, header.Size);
    return true;
}

static bool traceAuthorization(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    return visit(((const XL6WorkAuthorization*)raw)->owner.reference, context);
}

void xl6WorkDropAuthorization(XL6WorkAuthorization* provider)
{
    if (!provider) return;
    XL6WorkAuthorization** row = lockProvider(provider->runtime);
    if (*row == provider) *row = provider->next;
    unlockProvider();
    xworkRuntimeRelease(provider->runtime);
    (void)provider->owner.Drop(provider->owner.reference.Data);
    xrtFree(provider);
}

static bool destroyAuthorization(void* raw)
{
    xl6WorkDropAuthorization(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkMcpAuthorizationPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.mcp-authorization", .watchAlignment = 1, .callAlignment = 1,
    .TraceRaw = traceAuthorization, .Destroy = destroyAuthorization, .DestroyUnadopted = destroyAuthorization
};

int xl6WorkSetAuthorization(xwork_runtime* runtime, XL6WorkAuthorize callback, void* user,
                            const XL6SessionCallbackOwner* owner, XL6WorkAuthorization** output)
{
    *output = NULL;
    if (!callback || !user || !owner || !owner->reference.Data || !owner->Hold || !owner->Drop) return -1;
    XL6WorkAuthorization* provider = xrtCalloc(1, sizeof(*provider));
    if (!provider) return -1;
    provider->runtime = xworkRuntimeRef(runtime);
    if (!provider->runtime || !owner->Hold(owner->reference.Data)) {
        if (provider->runtime) xworkRuntimeRelease(provider->runtime);
        xrtFree(provider);
        return -1;
    }
    provider->thread = xrtThreadCurrentId();
    provider->callback = callback;
    provider->user = user;
    provider->owner = *owner;
    XL6WorkAuthorization** row = lockProvider(runtime);
    if (*row) {
        unlockProvider();
        xl6WorkDropAuthorization(provider);
        return 0;
    }
    *row = provider;
    unlockProvider();
    *output = provider;
    return 0;
}
