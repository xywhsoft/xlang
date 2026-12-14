#include "xlang_xredis_client.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_execution_resource.h>

/* Native reference counts include private worker and TCP references. Only the
 * last language owner requests fallback close. Dropping a retained reference
 * must never close another caller's connection. */
struct XL6RedisClient {
    xredisclient* Native;
    xatomic32 Owners;
};

struct XL6RedisRequest {
    xfuture* Future;
    xerror* AdmissionError;
};

typedef struct RedisEndpoint {
    XL6_NativeHandleAccessV1 Engine, Remote;
    XL6_ExecutionScopeV1 Scope;
} RedisEndpoint;

static bool enterEndpoint(RedisEndpoint* endpoint, xvalue* engine, xvalue* remote,
    const XL6_NativeHandlePolicyV1* policy, XL6RedisClient** result)
{
    *result = NULL;
    const xstrview handle = XRT_STR_LITERAL("handle");
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(engine, handle), xl6NetEngineHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &endpoint->Engine)) return false;
    if (xl6NativeHandleAccessBeginV1(xrtValueObjectGet(remote, handle), policy,
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &endpoint->Remote)) {
        if (xl6ExecutionResourceEnterV1(endpoint->Engine.raw, true, &endpoint->Scope)) {
            *result = xrtMalloc(sizeof(**result));
            if (*result) {
                (*result)->Native = NULL;
                xrtAtomic32Init(&(*result)->Owners, 1);
                return true;
            }
            xl6ExecutionResourceLeaveV1(&endpoint->Scope);
        }
        xl6NativeHandleAccessEndV1(&endpoint->Remote);
    }
    xl6NativeHandleAccessEndV1(&endpoint->Engine);
    return false;
}

static int leaveEndpoint(RedisEndpoint* endpoint, XL6RedisClient** result, bool connected)
{
    xerror* error = connected ? NULL : xrtTakeError();
    xl6ExecutionResourceLeaveV1(&endpoint->Scope);
    bool remoteEnded = xl6NativeHandleAccessEndV1(&endpoint->Remote);
    bool engineEnded = xl6NativeHandleAccessEndV1(&endpoint->Engine);
    if (connected && remoteEnded && engineEnded) return 0;
    if (connected) {
        error = xrtTakeError();
        xl6RedisClientRelease(*result);
    } else {
        xrtFree(*result);
    }
    *result = NULL;
    xrtSetErrorTake(error);
    return -1;
}

int xl6RedisClientConnect(xvalue* engine, xvalue* remote, uint64 affinity,
    const xredisclientconfig* config, XL6RedisClient** result)
{
    RedisEndpoint endpoint = {0};
    if (!enterEndpoint(&endpoint, engine, remote, xl6NetAddressHandlePolicyV1Get(), result)) return -1;
    bool connected = xredisClientConnect(endpoint.Scope.engine, endpoint.Remote.raw, affinity,
        config, &(*result)->Native);
    return leaveEndpoint(&endpoint, result, connected);
}

static const xredisclientinitconfig* setupView(xredisclientinitconfig* storage,
    const XL6RedisClientInitConfig* init, xbytesview username, xbytesview password, xbytesview name)
{
    if (!init) return NULL;
    *storage = (xredisclientinitconfig){init->Size, init->Mode, init->Flags, username, password,
        name, init->Database, init->Timeout, init->MaxWireBytes};
    return storage;
}

int xl6RedisClientConnectInit(xvalue* engine, xvalue* remote, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init,
    xbytesview username, xbytesview password, xbytesview name, XL6RedisClient** result)
{
    RedisEndpoint endpoint = {0};
    if (!enterEndpoint(&endpoint, engine, remote, xl6NetAddressHandlePolicyV1Get(), result)) return -1;
    xredisclientinitconfig setup;
    bool connected = xredisClientConnectInit(endpoint.Scope.engine, endpoint.Remote.raw, affinity,
        config, setupView(&setup, init, username, password, name), &(*result)->Native);
    return leaveEndpoint(&endpoint, result, connected);
}

int xl6RedisClientDialAddresses(xvalue* engine, xvalue* addresses, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const xredisclientdialconfig* dial,
    xbytesview username, xbytesview password, xbytesview name, XL6RedisClient** result)
{
    RedisEndpoint endpoint = {0};
    if (!enterEndpoint(&endpoint, engine, addresses, xl6NetAddressListHandlePolicyV1Get(), result)) return -1;
    xredisclientinitconfig setup;
    bool connected = xredisClientDialAddresses(endpoint.Scope.engine, endpoint.Remote.raw, affinity,
        config, setupView(&setup, init, username, password, name), dial, &(*result)->Native);
    return leaveEndpoint(&endpoint, result, connected);
}

/* Dial can post the first resolver access to a worker after returning. Keep
 * an independent resource owner until Closed, even if every Client view is
 * released immediately. The caller still joins the shared resolver separately. */
typedef struct RedisResolverOwner {
    xfuturewatch Watch;
    XL6_ExecutionResourceV1* Resource;
} RedisResolverOwner;

static void resolverClosed(void* data) { (void)data; }

static void dropResolver(void* data)
{
    RedisResolverOwner* owner = data;
    xl6ExecutionResourceReleaseV1(owner->Resource);
    xrtFree(owner);
}

int xl6RedisClientDial(xvalue* engine, xvalue* resolver, xstrview host, uint16 port, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const xredisclientdialconfig* dial,
    xbytesview username, xbytesview password, xbytesview name, XL6RedisClient** result)
{
    RedisEndpoint endpoint = {0};
    if (!enterEndpoint(&endpoint, engine, resolver, xl6NetResolverHandlePolicyV1Get(), result)) return -1;
    XL6_ExecutionScopeV1 scope = {0};
    if (!xl6ExecutionResourceEnterV1(endpoint.Remote.raw, true, &scope))
        return leaveEndpoint(&endpoint, result, false);
    RedisResolverOwner* owner = xrtMalloc(sizeof(*owner));
    bool connected = false;
    if (owner) {
        owner->Resource = xl6ExecutionResourceRetainV1(endpoint.Remote.raw);
        if (owner->Resource && xrtFutureWatchInit(&owner->Watch, resolverClosed, dropResolver, owner)) {
            xredisclientinitconfig setup;
            connected = xredisClientDial(endpoint.Scope.engine, scope.resolver, host, port, affinity,
                config, setupView(&setup, init, username, password, name), dial, &(*result)->Native);
        }
    }
    if (connected) {
        xfuture* closed = xredisClientClosed((*result)->Native);
        xfuturewatchresult added = closed ? xrtFutureWatchAdd(closed, &owner->Watch) : XFUTURE_WATCH_ERROR;
        /* Only PENDING transferred both storage and the release right. */
        if (added == XFUTURE_WATCH_PENDING) owner = NULL;
        if (added == XFUTURE_WATCH_ERROR) {
            xerror* error = xrtTakeError();
            xredisClientClose((*result)->Native);
            xredisClientRelease((*result)->Native);
            (*result)->Native = NULL;
            connected = false;
            xrtSetErrorTake(error);
        }
        xrtFutureDestroy(closed);
    }
    xerror* failure = connected ? NULL : xrtTakeError();
    if (owner) dropResolver(owner);
    xl6ExecutionResourceLeaveV1(&scope);
    if (!connected) xrtSetErrorTake(failure);
    return leaveEndpoint(&endpoint, result, connected);
}

int xl6RedisClientRetain(XL6RedisClient* client, XL6RedisClient** result)
{
    *result = NULL;
    if (!xredisClientRetain(client->Native)) return -1;
    xrtAtomic32FetchAdd(&client->Owners, 1, XMEMORY_RELAXED);
    *result = client;
    return 0;
}

void xl6RedisClientRelease(XL6RedisClient* client)
{
    if (!client) return;
    xredisclient* native = client->Native;
    if (xrtAtomic32FetchSub(&client->Owners, 1, XMEMORY_ACQ_REL) == 1) {
        xredisClientClose(native);
        xrtFree(client);
    }
    xredisClientRelease(native);
}

int xl6RedisClientReady(XL6RedisClient* client, xfuture** result)
{
    *result = xredisClientReady(client->Native);
    return *result ? 0 : -1;
}

int xl6RedisClientClosed(XL6RedisClient* client, xfuture** result)
{
    *result = xredisClientClosed(client->Native);
    return *result ? 0 : -1;
}

int xl6RedisClientInfo(XL6RedisClient* client, xredisclientinfo* info)
{
    return xredisClientInfo(client->Native, info);
}

bool xl6RedisClientClose(XL6RedisClient* client)
{
    return xredisClientClose(client->Native);
}

int xl6RedisClientTakePush(XL6RedisClient* client, xredisreply** result)
{
    *result = NULL;
    /* Valid, disjoint output. False is the normal empty-queue result. */
    xredisClientTakePush(client->Native, result);
    return 0;
}

int xl6RedisRequestAllocate(XL6RedisRequest** result)
{
    *result = xrtMalloc(sizeof(**result));
    if (!*result) return -1;
    **result = (XL6RedisRequest){0};
    return 0;
}

void xl6RedisRequestClear(XL6RedisRequest* request)
{
    xrtFutureDestroy(request->Future);
    xrtErrorFree(request->AdmissionError);
    *request = (XL6RedisRequest){0};
}

void xl6RedisRequestDestroy(XL6RedisRequest* request)
{
    if (!request) return;
    xl6RedisRequestClear(request);
    xrtFree(request);
}

static bool prepareRequest(XL6RedisRequest* request)
{
    xrtErrorFree(request->AdmissionError);
    request->AdmissionError = NULL;
    if (!request->Future) return true;
    xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "clear the previous request before reuse");
    request->AdmissionError = xrtTakeError();
    return false;
}

int xl6RedisClientCallAsync(XL6RedisClient* client, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisClientCallAsync(client->Native, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisClientCall(XL6RedisClient* client, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisClientCall(client->Native, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisRequestWaitFor(XL6RedisRequest* request, int64 timeout)
{
    return xrtFutureWaitFor(request->Future, timeout);
}

bool xl6RedisRequestCancel(XL6RedisRequest* request)
{
    return xrtFutureCancel(request->Future);
}

static const void* resolved(xfuture* future)
{
    xfutureresult result;
    if (!xrtFutureResult(future, &result)) return NULL;
    if (result.State == XFUTURE_RESOLVED && result.Value) return result.Value;
    if (result.Error) xrtSetErrorTake(xrtErrorRef(result.Error));
    else xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "missing Redis outcome");
    return NULL;
}

static bool raiseCause(const xerror* error)
{
    if (!error) return true;
    xrtSetErrorTake(xrtErrorRef(error));
    return false;
}

bool xl6RedisRequestRaiseAdmissionError(XL6RedisRequest* request)
{
    return raiseCause(request->AdmissionError);
}

static XL6RedisRequestResult requestResult(const xredisrequestresult* result)
{
    return (XL6RedisRequestResult){result->Status, result->Delivery, result->Reply != NULL, result->Cause != NULL};
}

int xl6RedisRequestPoll(XL6RedisRequest* request, XL6RedisRequestResult* output)
{
    *output = (XL6RedisRequestResult){0};
    if (!request->Future || xrtFutureState(request->Future) == XFUTURE_PENDING) return 0;
    const xredisrequestresult* result = resolved(request->Future);
    if (!result) return -1;
    *output = requestResult(result);
    return 1;
}

int xl6RedisRequestReply(XL6RedisRequest* request, xredisreply** output)
{
    *output = NULL;
    const xredisrequestresult* result = resolved(request->Future);
    if (!result) return -1;
    return result->Reply ? xl6RedisReplyRetain(result->Reply, output) : 0;
}

bool xl6RedisRequestRaiseCause(XL6RedisRequest* request)
{
    const xredisrequestresult* result = resolved(request->Future);
    return result && raiseCause(result->Cause);
}

int xl6RedisReadyPoll(xfuture* future, XL6RedisReadyResult* output)
{
    *output = (XL6RedisReadyResult){0};
    if (xrtFutureState(future) == XFUTURE_PENDING) return 0;
    const xredisreadyresult* result = resolved(future);
    if (!result) return -1;
    *output = (XL6RedisReadyResult){result->Status, result->Step, result->Protocol, result->Negotiated,
        result->Downgraded, result->Hello != NULL, result->Cause != NULL};
    return 1;
}

int xl6RedisReadyHello(xfuture* future, xredisreply** output)
{
    *output = NULL;
    const xredisreadyresult* result = resolved(future);
    if (!result) return -1;
    return result->Hello ? xl6RedisReplyRetain(result->Hello, output) : 0;
}

bool xl6RedisReadyRaiseCause(xfuture* future)
{
    const xredisreadyresult* result = resolved(future);
    return result && raiseCause(result->Cause);
}

/* Widths supply the command boundaries for a single pinned array of byte
 * views. Build descriptors only, never a second copy of any argument. */
enum { REDIS_LOCAL_COMMANDS = 8 };

static xredistransactioncommand* commandViews(const xbytesview* args, size_t argc,
    const size_t* widths, size_t count, xredistransactioncommand* local)
{
    if (count > XREDIS_TRANSACTION_COMMANDS_MAX) {
        xrtSetErrorInfo(XERR_ARGUMENT, "xrt.redis", XREDIS_CLIENT_ARGUMENT, "too many Redis transaction commands");
        return NULL;
    }
    xredistransactioncommand* commands = count <= REDIS_LOCAL_COMMANDS ? local : xrtMalloc(count * sizeof(*commands));
    if (!commands) return NULL;
    size_t offset = 0;
    for (size_t i = 0; i < count; ++i) {
        if (widths[i] > argc - offset) goto invalid;
        commands[i] = (xredistransactioncommand){args ? args + offset : NULL, widths[i]};
        offset += widths[i];
    }
    if (offset == argc) return commands;
invalid:
    if (commands != local) xrtFree(commands);
    xrtSetErrorInfo(XERR_ARGUMENT, "xrt.redis", XREDIS_CLIENT_ARGUMENT, "command widths do not cover the argument list");
    return NULL;
}

int xl6RedisClientTransaction(XL6RedisClient* client, const xbytesview* args, size_t argc,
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
    xredisadmission status = xredisClientTransaction(client->Native, count ? commands : NULL, count, config, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    if (commands != local) xrtFree(commands);
    return status;
}

int xl6RedisClientTransactionAsync(XL6RedisClient* client, const xbytesview* args, size_t argc,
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
    xredisadmission status = xredisClientTransactionAsync(client->Native, count ? commands : NULL, count, config, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    if (commands != local) xrtFree(commands);
    return status;
}

int xl6RedisClientWatch(XL6RedisClient* client, const xbytesview* args, size_t argc,
    const xrediswatchconfig* config,
    XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisClientWatch(client->Native, args, argc, config, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisClientWatchAsync(XL6RedisClient* client, const xbytesview* args, size_t argc,
    const xrediswatchconfig* config,
    XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisClientWatchAsync(client->Native, args, argc, config, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisWatchCall(xrediswatch* watch, const xbytesview* args, size_t argc,
    int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisWatchCall(watch, args, argc, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisWatchCallAsync(xrediswatch* watch, const xbytesview* args, size_t argc,
    int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisWatchCallAsync(watch, args, argc, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisWatchCommit(xrediswatch* watch, const xbytesview* args, size_t argc,
    const size_t* widths, size_t count, int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredistransactioncommand local[REDIS_LOCAL_COMMANDS];
    xredistransactioncommand* commands = commandViews(args, argc, widths, count, local);
    if (!commands) {
        request->AdmissionError = xrtTakeError();
        return XREDIS_ADMISSION_ERROR;
    }
    xredisadmission status = xredisWatchCommit(watch, count ? commands : NULL, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    if (commands != local) xrtFree(commands);
    return status;
}

int xl6RedisWatchCommitAsync(xrediswatch* watch, const xbytesview* args, size_t argc,
    const size_t* widths, size_t count, int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredistransactioncommand local[REDIS_LOCAL_COMMANDS];
    xredistransactioncommand* commands = commandViews(args, argc, widths, count, local);
    if (!commands) {
        request->AdmissionError = xrtTakeError();
        return XREDIS_ADMISSION_ERROR;
    }
    xredisadmission status = xredisWatchCommitAsync(watch, count ? commands : NULL, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    if (commands != local) xrtFree(commands);
    return status;
}

/* Request is the first member of the two extended outcomes. Only the
 * corresponding request policy exposes the typed accessors below. */
_Static_assert(offsetof(xredistransactionresult, Request) == 0, "Redis transaction request prefix");
_Static_assert(offsetof(xrediswatchresult, Request) == 0, "Redis WATCH request prefix");

int xl6RedisTransactionPoll(XL6RedisRequest* request, XL6RedisTransactionResult* output)
{
    *output = (XL6RedisTransactionResult){0};
    if (!request->Future || xrtFutureState(request->Future) == XFUTURE_PENDING) return 0;
    const xredistransactionresult* result = resolved(request->Future);
    if (!result) return -1;
    *output = (XL6RedisTransactionResult){requestResult(&result->Request), result->Execution,
        result->Commands, result->Queued, result->QueueErrors, result->QueueError != NULL};
    return 1;
}

int xl6RedisTransactionQueueError(XL6RedisRequest* request, xredisreply** output)
{
    *output = NULL;
    const xredistransactionresult* result = resolved(request->Future);
    if (!result) return -1;
    return result->QueueError ? xl6RedisReplyRetain(result->QueueError, output) : 0;
}

int xl6RedisWatchStartPoll(XL6RedisRequest* request, XL6RedisWatchResult* output)
{
    *output = (XL6RedisWatchResult){0};
    if (!request->Future || xrtFutureState(request->Future) == XFUTURE_PENDING) return 0;
    const xrediswatchresult* result = resolved(request->Future);
    if (!result) return -1;
    *output = (XL6RedisWatchResult){requestResult(&result->Request), result->Watch != NULL};
    return 1;
}

int xl6RedisWatchStartGet(XL6RedisRequest* request, xrediswatch** output)
{
    *output = NULL;
    const xrediswatchresult* result = resolved(request->Future);
    if (!result || !result->Watch || !xredisWatchRetain(result->Watch)) return -1;
    *output = result->Watch;
    return 0;
}

int xl6RedisWatchRetain(xrediswatch* watch, xrediswatch** output)
{
    *output = NULL;
    if (!xredisWatchRetain(watch)) return -1;
    *output = watch;
    return 0;
}

int xl6RedisWatchClosed(xrediswatch* watch, xfuture** output)
{
    *output = xredisWatchClosed(watch);
    return *output ? 0 : -1;
}

int xl6RedisWatchClosedPoll(xfuture* future, xrediswatchclosedresult* output)
{
    *output = (xrediswatchclosedresult){0};
    if (xrtFutureState(future) == XFUTURE_PENDING) return 0;
    const xrediswatchclosedresult* result = resolved(future);
    if (!result) return -1;
    *output = *result;
    return 1;
}

static bool releaseWatch(void* raw) { xredisWatchRelease(raw); return true; }

static bool releaseClient(void* raw) { xl6RedisClientRelease(raw); return true; }
static bool releaseObserver(void* raw) { xrtFutureDestroy(raw); return true; }
static bool releaseRequest(void* raw) { xl6RedisRequestDestroy(raw); return true; }

#define REDIS_POLICY(Name, Family, Drop, Flags) \
    const XL6_ForeignViewDescriptorV1 xl6Redis##Name##Policy = { \
        .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG, \
        .family = Family, .watchAlignment = 1, .callAlignment = 1, .Destroy = Drop, .flags = Flags \
    }
REDIS_POLICY(Client, "xredis.client", releaseClient, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(Ready, "xredis.ready", releaseObserver, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(Closed, "xredis.closed", releaseObserver, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(Request, "xredis.request", releaseRequest, 0);
REDIS_POLICY(TransactionRequest, "xredis.transaction.request", releaseRequest, 0);
REDIS_POLICY(WatchRequest, "xredis.watch.request", releaseRequest, 0);
REDIS_POLICY(Watch, "xredis.watch", releaseWatch, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(WatchClosed, "xredis.watch.closed", releaseObserver, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
#undef REDIS_POLICY
