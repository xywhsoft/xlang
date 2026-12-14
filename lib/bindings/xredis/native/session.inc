/* One controller reference keeps the callback state alive through native
 * Drop. Only language owners count toward the last-view close fallback. */
struct XL6RedisSession {
    xredissubscriptionsession* Native;
    xatomic32 Views, References;
    XL6RedisSessionHandlers Handlers;
    XL6RedisPoolOwner Owner;
    xvalue* EngineHandle;
};

struct XL6RedisSessionSlot {
    XL6RedisSession* Pending;
    xerror* AdmissionError;
};

struct XL6RedisSessionEvent {
    XL6RedisSession* Session;
    const xredissubscriptionsessioninfo* Info;
};

int xl6RedisSubscriptionSessionConfigInit(XL6RedisSessionConfig* output)
{
    xredissubscriptionsessionconfig config;
    if (!xredisSubscriptionSessionConfigInit(&config)) return 0;
    *output = (XL6RedisSessionConfig){config.Size, config.Protocol, config.Replay,
        config.AttemptTimeout, config.RetryMin, config.RetryMax, config.MaxFailures};
    return 1;
}

int xl6RedisSessionSlotAllocate(XL6RedisSessionSlot** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6RedisSessionSlotDestroy(XL6RedisSessionSlot* slot)
{
    if (!slot) return;
    xl6RedisSubscriptionSessionRelease(slot->Pending);
    xrtErrorFree(slot->AdmissionError);
    xrtFree(slot);
}

int xl6RedisSessionSlotTake(XL6RedisSessionSlot* slot, XL6RedisSession** output)
{
    *output = slot->Pending;
    if (!*output) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "no accepted session to take");
        return -1;
    }
    slot->Pending = NULL;
    return 0;
}

bool xl6RedisSessionSlotRaiseAdmissionError(XL6RedisSessionSlot* slot)
{
    return raiseCause(slot->AdmissionError);
}

static void releaseSessionStorage(XL6RedisSession* session)
{
    if (xrtAtomic32FetchSub(&session->References, 1, XMEMORY_ACQ_REL) == 1) xrtFree(session);
}

int xl6RedisSubscriptionSessionRetain(XL6RedisSession* session, XL6RedisSession** output)
{
    if (!xredisSubscriptionSessionRetain(session->Native)) return -1;
    xrtAtomic32FetchAdd(&session->References, 1, XMEMORY_RELAXED);
    xrtAtomic32FetchAdd(&session->Views, 1, XMEMORY_RELAXED);
    *output = session;
    return 0;
}

void xl6RedisSubscriptionSessionRelease(XL6RedisSession* session)
{
    if (!session) return;
    if (xrtAtomic32FetchSub(&session->Views, 1, XMEMORY_ACQ_REL) == 1)
        xredisSubscriptionSessionClose(session->Native);
    xredisSubscriptionSessionRelease(session->Native);
    releaseSessionStorage(session);
}

static bool sessionConnect(xnetengine* engine, uint64 attempt, int64 timeout, ptr data, xredisclient** output)
{
    XL6RedisSession* session = data;
    XL6RedisPoolConnectAttempt current = {0, attempt, timeout, engine, session->EngineHandle, NULL};
    xl6_error_scope scope = {0};
    xl6_error_result result;
    if (xl6ErrorScopeBegin(&scope)) {
        session->Handlers.Connect(&current, session->Handlers.Data);
        result = xl6ErrorScopeEnd(&scope);
    } else result = (xl6_error_result){false, xrtTakeError()};
    if (!result.ok) xl6CallbackFailureRecordV1(result);
    if (!current.Client) return false;
    *output = current.Client;
    return true;
}

static void sessionNotify(xredissubscriptionsession* native, const xredissubscriptionsessioninfo* info, ptr data)
{
    XL6RedisSession* session = data;
    /* XRT stores the output before it posts the first worker turn. */
    (void)native;
    XL6RedisSessionEvent event = {session, info};
    xl6_error_scope scope = {0};
    xl6_error_result result;
    if (xl6ErrorScopeBegin(&scope)) {
        session->Handlers.Notify(&event, session->Handlers.Data);
        result = xl6ErrorScopeEnd(&scope);
    } else result = (xl6_error_result){false, xrtTakeError()};
    if (!result.ok) xl6CallbackFailureRecordV1(result);
}

int xl6RedisSessionEventRetain(XL6RedisSessionEvent* event, XL6RedisSession** output)
{
    return xl6RedisSubscriptionSessionRetain(event->Session, output);
}

int xl6RedisSessionEventInfo(XL6RedisSessionEvent* event, xredissubscriptionsessioninfo* output)
{
    *output = *event->Info;
    return 1;
}

static void sessionDrop(ptr data)
{
    XL6RedisSession* session = data;
    if (session->Handlers.Drop) {
        xl6_error_scope scope = {0};
        xl6_error_result result;
        if (xl6ErrorScopeBegin(&scope)) {
            session->Handlers.Drop(session->Handlers.Data);
            result = xl6ErrorScopeEnd(&scope);
        } else result = (xl6_error_result){false, xrtTakeError()};
        if (!result.ok) xl6CallbackFailureRecordV1(result);
    }
    xrtValueRelease(session->EngineHandle);
    (void)session->Owner.Drop(session->Owner.reference.Data);
    releaseSessionStorage(session);
}

int xl6RedisSubscriptionSessionCreate(xvalue* engine, uint64 affinity, xredissubscriptions* store,
    const XL6RedisSessionConfig* config, XL6RedisSessionSlot* slot,
    const XL6RedisSessionHandlers* handlers, const XL6RedisPoolOwner* owner)
{
    xrtErrorFree(slot->AdmissionError);
    slot->AdmissionError = NULL;
    if (slot->Pending) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "take the previous session before reuse");
        slot->AdmissionError = xrtTakeError();
        return XREDIS_ADMISSION_ERROR;
    }
    XL6_NativeHandleAccessV1 access = {0};
    XL6_ExecutionScopeV1 scope = {0};
    xvalue* handle = xrtValueObjectGet(engine, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6NetEngineHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) {
        slot->AdmissionError = xrtTakeError();
        return XREDIS_ADMISSION_ERROR;
    }
    xredisadmission status = XREDIS_ADMISSION_ERROR;
    XL6RedisSession* session = NULL;
    bool entered = xl6ExecutionResourceEnterV1(access.raw, true, &scope);
    bool held = false;
    if (!entered) goto done;
    session = xrtCalloc(1, sizeof(*session));
    if (!session) goto done;
    session->EngineHandle = xrtValueRetain(handle);
    if (!session->EngineHandle || !owner->Hold(owner->reference.Data)) goto done;
    held = true;
    session->Handlers = *handlers;
    session->Owner = *owner;
    xrtAtomic32Init(&session->Views, 1);
    xrtAtomic32Init(&session->References, 2);
    xredissubscriptionsessionconfig options = {config->Size, sessionConnect,
        handlers->Notify ? sessionNotify : NULL, sessionDrop, session, config->Protocol, config->Replay,
        config->AttemptTimeout, config->RetryMin, config->RetryMax, config->MaxFailures};
    status = xredisSubscriptionSessionCreate(scope.engine, affinity, store, &options, &session->Native);
done:
    if (status == XREDIS_ADMISSION_ERROR) slot->AdmissionError = xrtTakeError();
    if (status == XREDIS_ADMISSION_ACCEPTED) slot->Pending = session;
    else if (session) {
        if (held) (void)owner->Drop(owner->reference.Data);
        if (session->EngineHandle) xrtValueRelease(session->EngineHandle);
        xrtFree(session);
    }
    if (entered) xl6ExecutionResourceLeaveV1(&scope);
    if (!xl6NativeHandleAccessEndV1(&access)) {
        xerror* failure = xrtTakeError();
        if (!slot->AdmissionError) slot->AdmissionError = failure;
        else xrtErrorFree(failure);
        xl6RedisSubscriptionSessionRelease(slot->Pending);
        slot->Pending = NULL;
        return XREDIS_ADMISSION_ERROR;
    }
    return status;
}

int xl6RedisSubscriptionSessionApply(XL6RedisSession* session, xredispubsubcommand command,
    const xbytesview* names, size_t count, uint64* revision)
{
    *revision = 0;
    return xredisSubscriptionSessionApply(session->Native, command, names, count, revision);
}

int xl6RedisSubscriptionSessionInfo(XL6RedisSession* session, xredissubscriptionsessioninfo* info)
{
    return xredisSubscriptionSessionInfo(session->Native, info);
}

bool xl6RedisSubscriptionSessionClose(XL6RedisSession* session)
{
    return xredisSubscriptionSessionClose(session->Native);
}

int xl6RedisSubscriptionSessionClosed(XL6RedisSession* session, xfuture** result)
{
    *result = xredisSubscriptionSessionClosed(session->Native);
    return *result ? 0 : -1;
}

int xl6RedisSessionClosedPoll(xfuture* future, xredissubscriptionsessionclosed* output)
{
    *output = (xredissubscriptionsessionclosed){0};
    if (xrtFutureState(future) == XFUTURE_PENDING) return 0;
    const xredissubscriptionsessionclosed* result = resolved(future);
    if (!result) return -1;
    *output = *result;
    return 1;
}

int xl6RedisSessionCurrentAllocate(xredissubscriptionsessioncurrent** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6RedisSessionCurrentClear(xredissubscriptionsessioncurrent* generation)
{
    if (generation->Client) xredisClientRelease(generation->Client);
    *generation = (xredissubscriptionsessioncurrent){0};
}

void xl6RedisSessionCurrentDestroy(xredissubscriptionsessioncurrent* generation)
{
    if (!generation) return;
    xl6RedisSessionCurrentClear(generation);
    xrtFree(generation);
}

int xl6RedisSubscriptionSessionCurrent(XL6RedisSession* session, xredissubscriptionsessioncurrent* generation,
    int* admission)
{
    if (generation->Client) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "clear the previous generation before reuse");
        return 0;
    }
    *admission = xredisSubscriptionSessionCurrent(session->Native, generation);
    return *admission != XREDIS_ADMISSION_ERROR;
}

/* Generation references permit reads only. Never acquire client close duty. */
static bool hasGeneration(const xredissubscriptionsessioncurrent* generation)
{
    if (generation->Client) return true;
    xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "no current subscription generation");
    return false;
}

int xl6RedisSessionCurrentTakePush(xredissubscriptionsessioncurrent* generation, xredisreply** output)
{
    *output = NULL;
    if (!hasGeneration(generation)) return -1;
    xredisClientTakePush(generation->Client, output);
    return 0;
}

int xl6RedisSessionCurrentInfo(xredissubscriptionsessioncurrent* generation, xredissubscriberinfo* info)
{
    return hasGeneration(generation) && xredisSubscriberInfo(generation->Client, info);
}

int xl6RedisSessionCurrentReadable(xredissubscriptionsessioncurrent* generation, XL6RedisRequest* signal)
{
    XL6RedisClient borrowed = {.Native = generation->Client};
    return xl6RedisSubscriberReadable(&borrowed, signal);
}

int xl6RedisSessionCurrentTakeBatch(xredissubscriptionsessioncurrent* generation, XL6RedisReplyBatch* batch, size_t* taken)
{
    if (!hasGeneration(generation)) return 0;
    XL6RedisClient borrowed = {.Native = generation->Client};
    return xl6RedisSubscriberTakeBatch(&borrowed, batch, taken);
}

int xl6RedisSessionCurrentClosed(xredissubscriptionsessioncurrent* generation, xfuture** output)
{
    if (!hasGeneration(generation)) return -1;
    *output = xredisClientClosed(generation->Client);
    return *output ? 0 : -1;
}

static bool releaseSession(void* raw) { xl6RedisSubscriptionSessionRelease(raw); return true; }
static bool releaseSessionSlot(void* raw) { xl6RedisSessionSlotDestroy(raw); return true; }
static bool releaseSessionCurrent(void* raw) { xl6RedisSessionCurrentDestroy(raw); return true; }

REDIS_POLICY(Session, "xredis.subscription.session", releaseSession, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(SessionSlot, "xredis.subscription.session.slot", releaseSessionSlot, 0);
REDIS_POLICY(SessionCurrent, "xredis.subscription.session.current", releaseSessionCurrent, 0);
REDIS_POLICY(SessionClosed, "xredis.subscription.session.closed", releaseObserver, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
