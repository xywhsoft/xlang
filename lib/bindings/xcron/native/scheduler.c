#include "xlang_xcron_scheduler.h"

static bool schedulerError(xerrkind kind, cstr message)
{
    xrtSetErrorInfo(kind, "xrt.cron.scheduler", (int32)kind, message);
    return false;
}

struct XL6XcronEntry {
    xcroncallback callback;
    void* context;
    XL6XcronCallbackOwner owner;
};

typedef struct XL6XcronSlot {
    XL6XcronScheduler* scheduler;
    XL6XcronEntry entry;
} XL6XcronSlot;

typedef struct XL6XcronWakeState {
    xcronscheduler* scheduler;
    xatomic32 refs;
    xatomic32 active;
} XL6XcronWakeState;

struct XL6XcronWake {
    XL6XcronWakeState* state;
};

struct XL6XcronScheduler {
    xcronscheduler* native;
    XL6XcronWakeState* wake;
    size_t capacity;
    bool active;
    XL6XcronSlot slots[];
};

#define XL6_XCRON_WAKE_CLOSED UINT32_MAX

static bool beginScheduler(XL6XcronScheduler* scheduler)
{
    if (!scheduler->native || scheduler->active)
        return schedulerError(XERR_STATE, "scheduler operation is active or closed");
    scheduler->active = true;
    return true;
}

static bool dropOwner(const XL6XcronCallbackOwner* owner)
{
    if (owner->Drop == NULL) return true;
    xerror* earlier = xrtTakeError();
    bool ok = owner->Drop(owner->reference.Data);
    if (earlier != NULL) {
        xrtErrorFree(xrtTakeError());
        xrtSetErrorTake(earlier);
    } else if (!ok && !xrtGetError()) {
        schedulerError(XERR_STATE, "scheduler callback release failed");
    }
    return ok;
}

static bool holdOwner(const XL6XcronCallbackOwner* owner)
{
    if (owner->Hold(owner->reference.Data)) return true;
    if (!xrtGetError()) schedulerError(XERR_STATE, "scheduler callback retention failed");
    return false;
}

static bool validCallback(xcroncallback callback, const XL6XcronCallbackOwner* owner)
{
    return callback && owner && owner->Hold && owner->Drop && owner->reference.Data && owner->reference.Ops;
}

/* The prepared handle and each live slot own independent references to
 * the same callback. No scheduler ever borrows the handle's storage. */
int xl6XcronPrepare(xcroncallback callback, void* context, const XL6XcronCallbackOwner* owner,
    XL6XcronEntry** output)
{
    *output = NULL;
    if (!validCallback(callback, owner)) {
        schedulerError(XERR_ARGUMENT, "scheduler requires an owned callback");
        return -1;
    }
    XL6XcronEntry* entry = xrtMalloc(sizeof(*entry));
    if (!entry) return -1;
    if (!holdOwner(owner)) {
        xrtFree(entry);
        return -1;
    }
    *entry = (XL6XcronEntry){callback, context, *owner};
    *output = entry;
    return 0;
}

void xl6XcronPreparedFree(XL6XcronEntry* entry)
{
    if (!entry) return;
    (void)dropOwner(&entry->owner);
    xrtFree(entry);
}

static bool destroyPrepared(void* raw)
{
    xl6XcronPreparedFree(raw);
    return true;
}

static bool tracePrepared(const void* raw, XL6_ModuleOwnershipVisit visit, void* user)
{
    const XL6XcronEntry* entry = raw;
    return visit(entry->owner.reference, user);
}

const XL6_ForeignViewDescriptorV1 xl6XcronPreparedPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xcron.prepared_callback",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyPrepared,
    .TraceRaw = tracePrepared
};

static bool retireSlot(XL6XcronSlot* slot)
{
    if (!slot->entry.callback) return true;
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) return false;
    XL6XcronCallbackOwner owner = slot->entry.owner;
    slot->entry = (XL6XcronEntry){0};
    bool ended = xrtOwnershipScopeEnd(&mutation);
    return dropOwner(&owner) && ended;
}

/* In the pinned implementation the last occurrence clears the native slot
 * before invoking its callback. The public callback has no retirement flag.
 * Inspect that same slot so the owning closure drops after its final call. */
static void invokeSlot(void* raw)
{
    XL6XcronSlot* slot = raw;
    XL6XcronScheduler* scheduler = slot->scheduler;
    bool terminal = !xl6XcronSlotLiveV1(scheduler->native, (uint32)(slot - scheduler->slots), slot);
    XL6XcronEntry entry = slot->entry;
    bool held = holdOwner(&entry.owner);
    if (held) entry.callback(entry.context);
    if (terminal) (void)retireSlot(slot);
    if (held) (void)dropOwner(&entry.owner);
}

static void dropWakeState(XL6XcronWakeState* state)
{
    if (state && xrtAtomic32FetchSub(&state->refs, 1, XMEMORY_ACQ_REL) == 1) xrtFree(state);
}

static bool requestSchedulerClose(void* raw)
{
    XL6XcronScheduler* scheduler = raw;
    if (scheduler->active) return schedulerError(XERR_STATE, "scheduler operation is active");
    if (scheduler->wake) {
        uint32 previous = 0;
        if (!xrtAtomic32CompareExchange(&scheduler->wake->active, &previous, XL6_XCRON_WAKE_CLOSED,
                XMEMORY_ACQ_REL, XMEMORY_ACQUIRE) && previous != XL6_XCRON_WAKE_CLOSED)
            return schedulerError(XERR_STATE, "scheduler wake is active");
    }
    return true;
}

static bool destroyScheduler(void* raw)
{
    XL6XcronScheduler* scheduler = raw;
    if (!requestSchedulerClose(scheduler)) return false;
    if (scheduler->native) {
        if (!xcronSchedulerDestroy(scheduler->native)) return false;
        scheduler->native = NULL;
    }
    bool occupied = false;
    for (size_t index = 0; index < scheduler->capacity; ++index) {
        XL6XcronSlot* slot = &scheduler->slots[index];
        (void)retireSlot(slot);
        occupied |= slot->entry.callback != NULL;
    }
    if (occupied) return false;
    dropWakeState(scheduler->wake);
    xrtFree(scheduler);
    return true;
}

static bool traceScheduler(const void* raw, XL6_ModuleOwnershipVisit visit, void* user)
{
    const XL6XcronScheduler* scheduler = raw;
    for (size_t index = 0; index < scheduler->capacity; ++index) {
        const XL6XcronEntry* entry = &scheduler->slots[index].entry;
        if (entry->callback && !visit(entry->owner.reference, user)) return false;
    }
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XcronSchedulerPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xcron.scheduler",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyScheduler,
    .TraceRaw = traceScheduler,
    .flags = XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE | XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE,
    .DestroyUnadopted = destroyScheduler,
    .RequestClose = requestSchedulerClose
};

int xl6XcronSchedulerCreate(size_t capacity, int dialect, XL6XcronScheduler** output)
{
    *output = NULL;
    if (!capacity || capacity >= UINT32_MAX || (dialect != XCRON_UNIX5 && dialect != XCRON_SECONDS6) ||
        capacity > (SIZE_MAX - sizeof(XL6XcronScheduler)) / sizeof(XL6XcronSlot)) {
        schedulerError(XERR_ARGUMENT, "invalid scheduler capacity or dialect");
        return -1;
    }
    XL6XcronScheduler* scheduler = xrtCalloc(1, sizeof(*scheduler) + capacity * sizeof(XL6XcronSlot));
    if (!scheduler) return -1;
    if (!xcronSchedulerCreate(capacity, (xcrondialect)dialect, &scheduler->native)) {
        xrtFree(scheduler);
        return -1;
    }
    scheduler->capacity = capacity;
    *output = scheduler;
    return 0;
}

void xl6XcronSchedulerRollback(XL6XcronScheduler* scheduler)
{
    (void)destroyScheduler(scheduler);
}

int xl6XcronSchedulerAdd(XL6XcronScheduler* scheduler, xstrview expression, xcroncallback callback,
    void* context, const XL6XcronCallbackOwner* owner, xcronjobid* output)
{
    if (!beginScheduler(scheduler)) return 0;
    xcronscheduler* native = scheduler->native;
    uint32 index = xl6XcronNextSlotV1(native);
    bool ok = false;
    if (!validCallback(callback, owner)) {
        schedulerError(XERR_ARGUMENT, "scheduler requires an owned callback");
    } else if (index == UINT32_MAX) {
        ok = xcronSchedulerAdd(native, expression, callback, context, output);
    } else {
        XL6XcronSlot* slot = &scheduler->slots[index];
        if (retireSlot(slot) && holdOwner(owner)) {
            xrtownershipscope mutation = {0};
            if (xrtOwnershipMutationBegin(&mutation)) {
                slot->scheduler = scheduler;
                slot->entry = (XL6XcronEntry){callback, context, *owner};
                ok = xrtOwnershipScopeEnd(&mutation) && xcronSchedulerAdd(native, expression, invokeSlot, slot, output);
                if (!ok) (void)retireSlot(slot);
            } else {
                (void)dropOwner(owner);
            }
        }
    }
    scheduler->active = false;
    return ok;
}

int xl6XcronSchedulerAddPrepared(XL6XcronScheduler* scheduler, xstrview expression,
    XL6XcronEntry* entry, xcronjobid* output)
{
    return xl6XcronSchedulerAdd(scheduler, expression, entry->callback, entry->context, &entry->owner, output);
}

bool xl6XcronSchedulerRemove(XL6XcronScheduler* scheduler, xcronjobid job)
{
    if (!beginScheduler(scheduler)) return false;
    bool ok = xcronSchedulerRemove(scheduler->native, job);
    /* The pinned version encodes the one-based slot in the low 32 bits.
     * Accept that index only after native validation of the complete ID. */
    if (ok) ok = retireSlot(&scheduler->slots[(uint32)job - 1]);
    scheduler->active = false;
    return ok;
}

int xl6XcronSchedulerPoll(XL6XcronScheduler* scheduler, xcronpoll* output)
{
    if (!beginScheduler(scheduler)) return XCRON_SCHEDULE_ERROR;
    int status = xcronSchedulerPoll(scheduler->native, output);
    scheduler->active = false;
    return status;
}

int xl6XcronSchedulerWait(XL6XcronScheduler* scheduler, int64 timeout, xcronpoll* output)
{
    if (!beginScheduler(scheduler)) return XCRON_SCHEDULE_ERROR;
    int status = xcronSchedulerWait(scheduler->native, timeout, output);
    scheduler->active = false;
    return status;
}

bool xl6XcronSchedulerWake(XL6XcronScheduler* scheduler)
{
    return xcronSchedulerWake(scheduler->native);
}

void xl6XcronWakeFree(XL6XcronWake* wake)
{
    dropWakeState(wake->state);
    xrtFree(wake);
}

static bool destroyWake(void* raw)
{
    xl6XcronWakeFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XcronWakePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xcron.scheduler_wake",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyWake,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

int xl6XcronSchedulerWakeHandle(XL6XcronScheduler* scheduler, XL6XcronWake** output)
{
    *output = NULL;
    XL6XcronWake* handle = xrtMalloc(sizeof(*handle));
    if (!handle) return -1;
    if (!scheduler->wake) {
        XL6XcronWakeState* state = xrtMalloc(sizeof(*state));
        if (!state) {
            xrtFree(handle);
            return -1;
        }
        state->scheduler = scheduler->native;
        xrtAtomic32Init(&state->active, 0);
        xrtAtomic32Init(&state->refs, 1);
        scheduler->wake = state;
    }
    XL6XcronWakeState* state = scheduler->wake;
    if (xrtAtomic32Load(&state->refs, XMEMORY_RELAXED) == UINT32_MAX) {
        xrtFree(handle);
        schedulerError(XERR_RANGE, "scheduler wake handle limit reached");
        return -1;
    }
    (void)xrtAtomic32FetchAdd(&state->refs, 1, XMEMORY_RELAXED);
    handle->state = state;
    *output = handle;
    return 0;
}

bool xl6XcronWakeSignal(XL6XcronWake* wake)
{
    XL6XcronWakeState* state = wake->state;
    uint32 active = xrtAtomic32Load(&state->active, XMEMORY_ACQUIRE);
    do {
        if (active == XL6_XCRON_WAKE_CLOSED) return schedulerError(XERR_STATE, "scheduler is closed");
        if (active == XL6_XCRON_WAKE_CLOSED - 1) return schedulerError(XERR_RANGE, "scheduler wake limit reached");
    } while (!xrtAtomic32CompareExchange(&state->active, &active, active + 1, XMEMORY_ACQ_REL, XMEMORY_ACQUIRE));
    bool ok = xcronSchedulerWake(state->scheduler);
    (void)xrtAtomic32FetchSub(&state->active, 1, XMEMORY_RELEASE);
    return ok;
}
