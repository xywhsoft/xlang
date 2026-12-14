/* Fixed-membership pools share the client unit's private request and view
 * helpers. A creation slot belongs to its caller until take() succeeds. */

struct XL6RedisPool {
    xredispool* Native;
    xatomic32 Owners;
};

struct XL6RedisPoolSlot {
    XL6RedisPool* Pending;
    xerror* AdmissionError;
};

int xl6RedisPoolSlotAllocate(XL6RedisPoolSlot** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6RedisPoolSlotDestroy(XL6RedisPoolSlot* slot)
{
    if (!slot) return;
    xl6RedisPoolRelease(slot->Pending);
    xrtErrorFree(slot->AdmissionError);
    xrtFree(slot);
}

int xl6RedisPoolSlotTake(XL6RedisPoolSlot* slot, XL6RedisPool** output)
{
    *output = slot->Pending;
    if (!*output) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "no accepted pool to take");
        return -1;
    }
    slot->Pending = NULL;
    return 0;
}

bool xl6RedisPoolSlotRaiseAdmissionError(XL6RedisPoolSlot* slot)
{
    return raiseCause(slot->AdmissionError);
}

typedef struct RedisPoolInput {
    XL6_NativeHandleAccessV1 Engine;
    XL6_ExecutionScopeV1 Scope;
    xredisclient* Local[8];
    xredisclient** Members;
    XL6RedisPool* Owner;
} RedisPoolInput;

static bool preparePool(RedisPoolInput* input, xvalue* engine, XL6RedisClient* const* clients,
    size_t count, XL6RedisPoolSlot* slot)
{
    xrtErrorFree(slot->AdmissionError);
    slot->AdmissionError = NULL;
    if (slot->Pending) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "take the previous pool before reuse");
        slot->AdmissionError = xrtTakeError();
        return false;
    }
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(engine, XRT_STR_LITERAL("handle")),
            xl6NetEngineHandlePolicyV1Get(), XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &input->Engine)) {
        slot->AdmissionError = xrtTakeError();
        return false;
    }
    bool entered = xl6ExecutionResourceEnterV1(input->Engine.raw, true, &input->Scope);
    if (entered) {
        /* Leave invalid counts to XRT without using them in an allocation. */
        if (count && count <= 65536) {
            input->Members = count <= 8 ? input->Local : xrtMalloc(count * sizeof(*input->Members));
            if (!input->Members) goto failed;
            for (size_t i = 0; i < count; ++i) input->Members[i] = clients[i]->Native;
        }
        input->Owner = xrtMalloc(sizeof(*input->Owner));
        if (input->Owner) {
            input->Owner->Native = NULL;
            xrtAtomic32Init(&input->Owner->Owners, 1);
            return true;
        }
    }
failed:
    slot->AdmissionError = xrtTakeError();
    if (input->Members != input->Local) xrtFree(input->Members);
    if (entered) xl6ExecutionResourceLeaveV1(&input->Scope);
    xl6NativeHandleAccessEndV1(&input->Engine);
    return false;
}

static int publishPool(RedisPoolInput* input, XL6RedisClient* const* clients, size_t count,
    XL6RedisPoolSlot* slot, xredisadmission status)
{
    if (status == XREDIS_ADMISSION_ERROR) slot->AdmissionError = xrtTakeError();
    if (status == XREDIS_ADMISSION_ACCEPTED) {
        /* The array projection pins every client through this point. Native
         * failure unclaims all prior members, so never mark them on rejection. */
        for (size_t i = 0; i < count; ++i) xrtAtomic32Store(&clients[i]->Pooled, 1, XMEMORY_RELEASE);
        slot->Pending = input->Owner;
    } else xrtFree(input->Owner);
    if (input->Members != input->Local) xrtFree(input->Members);
    xl6ExecutionResourceLeaveV1(&input->Scope);
    if (!xl6NativeHandleAccessEndV1(&input->Engine)) {
        xerror* failure = xrtTakeError();
        if (!slot->AdmissionError) slot->AdmissionError = failure;
        else xrtErrorFree(failure);
        xl6RedisPoolRelease(slot->Pending);
        slot->Pending = NULL;
        return XREDIS_ADMISSION_ERROR;
    }
    return status;
}

int xl6RedisPoolCreate(xvalue* engine, uint64 affinity, XL6RedisClient* const* clients,
    size_t count, const xredispoolconfig* config, XL6RedisPoolSlot* slot)
{
    RedisPoolInput input = {0};
    if (!preparePool(&input, engine, clients, count, slot)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisPoolCreate(input.Scope.engine, affinity, input.Members,
        count, config, &input.Owner->Native);
    return publishPool(&input, clients, count, slot, status);
}

int xl6RedisSharedPoolCreate(xvalue* engine, uint64 affinity, XL6RedisClient* const* clients,
    size_t count, const xredispoolconfig* config, XL6RedisPoolSlot* slot)
{
    RedisPoolInput input = {0};
    if (!preparePool(&input, engine, clients, count, slot)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisSharedPoolCreate(input.Scope.engine, affinity, input.Members,
        count, config, &input.Owner->Native);
    return publishPool(&input, clients, count, slot, status);
}

int xl6RedisPoolRetain(XL6RedisPool* pool, XL6RedisPool** output)
{
    *output = NULL;
    if (!xredisPoolRetain(pool->Native)) return -1;
    xrtAtomic32FetchAdd(&pool->Owners, 1, XMEMORY_RELAXED);
    *output = pool;
    return 0;
}

void xl6RedisPoolRelease(XL6RedisPool* pool)
{
    if (!pool) return;
    xredispool* native = pool->Native;
    if (xrtAtomic32FetchSub(&pool->Owners, 1, XMEMORY_ACQ_REL) == 1) {
        xredisPoolClose(native);
        xrtFree(pool);
    }
    xredisPoolRelease(native);
}

int xl6RedisPoolInfo(XL6RedisPool* pool, xredispoolinfo* output)
{
    return xredisPoolInfo(pool->Native, output);
}

bool xl6RedisPoolClose(XL6RedisPool* pool)
{
    return xredisPoolClose(pool->Native);
}

int xl6RedisPoolClosed(XL6RedisPool* pool, xfuture** output)
{
    *output = xredisPoolClosed(pool->Native);
    return *output ? 0 : -1;
}

int xl6RedisLeaseRetain(xredislease* lease, xredislease** output)
{
    *output = NULL;
    if (!xredisLeaseRetain(lease)) return -1;
    *output = lease;
    return 0;
}

int xl6RedisLeaseClosed(xredislease* lease, xfuture** output)
{
    *output = xredisLeaseClosed(lease);
    return *output ? 0 : -1;
}

int xl6RedisLeaseClosedPoll(xfuture* future, xredisleaseclosedresult* output)
{
    *output = (xredisleaseclosedresult){0};
    if (xrtFutureState(future) == XFUTURE_PENDING) return 0;
    const xredisleaseclosedresult* result = resolved(future);
    if (!result) return -1;
    *output = *result;
    return 1;
}

int xl6RedisLeasePoll(XL6RedisRequest* request, XL6RedisLeaseResult* output)
{
    *output = (XL6RedisLeaseResult){0};
    if (!request->Future || xrtFutureState(request->Future) == XFUTURE_PENDING) return 0;
    const xredisleaseresult* result = resolved(request->Future);
    if (!result) return -1;
    *output = (XL6RedisLeaseResult){result->Status, result->Lease != NULL};
    return 1;
}

int xl6RedisLeaseGet(XL6RedisRequest* request, xredislease** output)
{
    *output = NULL;
    const xredisleaseresult* result = resolved(request->Future);
    if (!result || !result->Lease) return result ? 0 : -1;
    return xl6RedisLeaseRetain(result->Lease, output);
}

_Static_assert(offsetof(xredisaskingresult, Query) == 0, "ASKING query must be the request prefix");

int xl6RedisAskingPoll(XL6RedisRequest* request, XL6RedisAskingResult* output)
{
    *output = (XL6RedisAskingResult){0};
    if (!request->Future || xrtFutureState(request->Future) == XFUTURE_PENDING) return 0;
    const xredisaskingresult* result = resolved(request->Future);
    if (!result) return -1;
    *output = (XL6RedisAskingResult){requestResult(&result->Query), requestResult(&result->Control),
        result->ControlReceived};
    return 1;
}

int xl6RedisAskingControlReply(XL6RedisRequest* request, xredisreply** output)
{
    *output = NULL;
    const xredisaskingresult* result = resolved(request->Future);
    if (!result) return -1;
    return result->Control.Reply ? xl6RedisReplyRetain(result->Control.Reply, output) : 0;
}

bool xl6RedisAskingRaiseControlCause(XL6RedisRequest* request)
{
    const xredisaskingresult* result = resolved(request->Future);
    return result && raiseCause(result->Control.Cause);
}

int xl6RedisPoolAcquire(XL6RedisPool* pool, int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisPoolAcquire(pool->Native, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisLeaseCall(xredislease* lease, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisLeaseCall(lease, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisLeaseAskingCall(xredislease* lease, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisLeaseAskingCall(lease, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisSharedPoolCall(XL6RedisPool* pool, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisSharedPoolCall(pool->Native, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisSharedPoolAskingCall(XL6RedisPool* pool, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisSharedPoolAskingCall(pool->Native, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisLeaseWatch(xredislease* lease, const xbytesview* args, size_t argc,
    const xrediswatchconfig* config,
    XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisLeaseWatch(lease, args, argc, config, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisLeaseTransaction(xredislease* lease, const xbytesview* args, size_t argc,
    const size_t* widths, size_t count, const xredistransactionconfig* config,
    int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredistransactioncommand local[REDIS_LOCAL_COMMANDS];
    xredistransactioncommand* commands = commandViews(args, argc, widths, count, local);
    if (!commands) {
        request->AdmissionError = xrtTakeError();
        return XREDIS_ADMISSION_ERROR;
    }
    xredisadmission status = xredisLeaseTransaction(lease, count ? commands : NULL, count, config, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    if (commands != local) xrtFree(commands);
    return status;
}

int xl6RedisPoolAcquireAsync(XL6RedisPool* pool, int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisPoolAcquireAsync(pool->Native, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisLeaseCallAsync(xredislease* lease, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisLeaseCallAsync(lease, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisLeaseAskingCallAsync(xredislease* lease, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisLeaseAskingCallAsync(lease, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisSharedPoolCallAsync(XL6RedisPool* pool, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisSharedPoolCallAsync(pool->Native, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisSharedPoolAskingCallAsync(XL6RedisPool* pool, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisSharedPoolAskingCallAsync(pool->Native, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisLeaseWatchAsync(xredislease* lease, const xbytesview* args, size_t argc,
    const xrediswatchconfig* config,
    XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisLeaseWatchAsync(lease, args, argc, config, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisLeaseTransactionAsync(xredislease* lease, const xbytesview* args, size_t argc,
    const size_t* widths, size_t count, const xredistransactionconfig* config,
    int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredistransactioncommand local[REDIS_LOCAL_COMMANDS];
    xredistransactioncommand* commands = commandViews(args, argc, widths, count, local);
    if (!commands) {
        request->AdmissionError = xrtTakeError();
        return XREDIS_ADMISSION_ERROR;
    }
    xredisadmission status = xredisLeaseTransactionAsync(lease, count ? commands : NULL, count, config, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    if (commands != local) xrtFree(commands);
    return status;
}

static bool releasePoolSlot(void* raw) { xl6RedisPoolSlotDestroy(raw); return true; }
static bool releasePool(void* raw) { xl6RedisPoolRelease(raw); return true; }
static bool releaseLease(void* raw) { xredisLeaseRelease(raw); return true; }

REDIS_POLICY(Pool, "xredis.pool", releasePool, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(SharedPool, "xredis.shared.pool", releasePool, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(PoolSlot, "xredis.pool.slot", releasePoolSlot, 0);
REDIS_POLICY(SharedPoolSlot, "xredis.shared.pool.slot", releasePoolSlot, 0);
REDIS_POLICY(Lease, "xredis.lease", releaseLease, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(LeaseClosed, "xredis.lease.closed", releaseObserver, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(LeaseRequest, "xredis.lease.request", releaseRequest, 0);
REDIS_POLICY(AskingRequest, "xredis.asking.request", releaseRequest, 0);
