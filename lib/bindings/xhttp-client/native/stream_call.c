#include "xlang_http_stream_call.h"
#include "stream_slot.h"

typedef struct StreamCallbacks {
    XL6XhttpStreamHandlers Handlers;
    XL6XhttpCallbackOwner Owner;
    volatile int32 References;
} StreamCallbacks;

typedef struct StreamStart {
    xhttp1exchange* Exchange;
    const xhttp1callconfig* Config;
    xhttp1callevents Events;
    XL6XhttpUpgradeSlot* Slot;
    void* Stream;
    bool Tls;
    xhttp1call* Call;
    xerror* Error;
    xevent Ready;
    xatomic32 Returned;
} StreamStart;

static void releaseStreamHandlers(StreamCallbacks* bridge)
{
    if (xrtRefRelease(&bridge->References) != 0) return;
    xerror* error = xrtTakeError();
    (void)bridge->Owner.Drop(bridge->Owner.reference.Data);
    xrtFree(bridge);
    if (error) xrtSetErrorTake(error);
}

static void streamProgress(xhttp1call* call, xhttp1progress event, size_t count, void* opaque)
{
    StreamCallbacks* bridge = opaque;
    xrtRefRetain(&bridge->References);
    bridge->Handlers.Progress(call, (uint32)event, count, bridge->Handlers.Data);
    releaseStreamHandlers(bridge);
}

static void streamDone(xhttp1call* call, const xhttp1callresult* result, void* opaque)
{
    StreamCallbacks* bridge = opaque;
    XL6XhttpStreamEnd end = {{NULL, result->Response, result->Tcp, result->Tls}, result};
    bridge->Handlers.Done(call, &end, bridge->Handlers.Data);
    xerror* error = xrtTakeError();
    xrtHttpResponseDestroy(end.Handles.Response);
    xl6XhttpUpgradeAbortTcp(end.Handles.Tcp);
    xl6XhttpUpgradeAbortTls(end.Handles.Tls);
    xrtSetErrorTake(error);
    releaseStreamHandlers(bridge);
}

/* This is the only place where the transport and exchange change owners.
 * No user callback can run until this worker returns to its event loop. */
static void startOnWorker(StreamStart* start)
{
    if (start->Tls)
        start->Call = xrtHttp1CallTls(start->Stream, start->Exchange, start->Config, &start->Events);
    else
        start->Call = xrtHttp1CallTcp(start->Stream, start->Exchange, start->Config, &start->Events);
    if (start->Call) xl6XhttpSlotPublish(start->Slot, start->Tls, NULL);
}

static void postedStart(xnetworker* worker, void* opaque)
{
    (void)worker;
    StreamStart* start = opaque;
    xerror* prior = xrtTakeError();
    startOnWorker(start);
    if (!start->Call) start->Error = xrtTakeError();
    xrtSetErrorTake(prior);
    (void)xrtEventSet(&start->Ready);
    xrtAtomic32Store(&start->Returned, 1, XMEMORY_RELEASE);
}

static void submitToWorker(StreamStart* start)
{
    xnetstream* raw = start->Tls ? xrtTlsStreamTransport(start->Stream) : start->Stream;
    xnetworker* worker = raw ? xrtNetStreamWorker(raw) : NULL;
    if (!worker) {
        xrtSetErrorKind(XERR_STATE);
        return;
    }
    if (xrtNetWorkerIsCurrent(worker)) {
        startOnWorker(start);
        return;
    }
    xnetengine* engine = xrtNetWorkerEngine(worker);
    if (xrtNetEngineCurrent(engine)) {
        xrtSetErrorKind(XERR_STATE);
        return;
    }
    if (!xrtEventInit(&start->Ready, true, false)) return;
    xrtAtomic32Init(&start->Returned, 0);
    if (xrtNetEnginePost(engine, xrtNetWorkerIndex(worker), postedStart, start)) {
        /* A posted task owns the stack arguments until its last store.
         * Even an event operation failure cannot end this loan early. */
        while (!xrtAtomic32Load(&start->Returned, XMEMORY_ACQUIRE))
            (void)xrtEventWaitFor(&start->Ready, 50);
    } else start->Error = xrtTakeError();
    (void)xrtEventUnit(&start->Ready);
    if (start->Error) xrtSetErrorTake(start->Error);
}

static int beginStreamCall(XL6XhttpUpgradeSlot* slot, const xhttprequest* request,
    const xhttp1callconfig* config, const xhttp1exchangeconfig* exchangeConfig,
    const XL6XhttpStreamHandlers* handlers, const XL6XhttpCallbackOwner* owner,
    xhttp1call** output, bool tls)
{
    *output = NULL;
    StreamStart start = {.Slot = slot, .Tls = tls, .Config = config};
    start.Stream = xl6XhttpSlotReserve(slot, tls);
    if (!start.Stream) {
        xrtSetErrorKind(XERR_STATE);
        return -1;
    }
    StreamCallbacks* bridge = NULL;
    if (xl6XhttpExchangeOpen(request, exchangeConfig, &start.Exchange) == 0) {
        bridge = xrtMalloc(sizeof(*bridge));
        if (bridge) {
            *bridge = (StreamCallbacks){*handlers, *owner, 1};
            if (!owner->Hold(owner->reference.Data)) {
                xrtFree(bridge);
                bridge = NULL;
            } else {
                xrtHttp1CallEventsInit(&start.Events);
                start.Events.Done = streamDone;
                if (handlers->Progress) start.Events.Progress = streamProgress;
                start.Events.Data = bridge;
                submitToWorker(&start);
            }
        }
    }
    if (start.Call) {
        *output = start.Call;
        return 0;
    }
    xerror* cause = xrtTakeError();
    xl6XhttpSlotPublish(slot, tls, start.Stream);
    xrtHttp1ExchangeDestroy(start.Exchange);
    if (bridge) releaseStreamHandlers(bridge);
    if (cause) xrtSetErrorTake(cause);
    else xrtSetErrorKind(XERR_STATE);
    return -1;
}

int xl6XhttpStreamCallTcp(XL6XhttpUpgradeSlot* slot, const xhttprequest* request,
    const xhttp1callconfig* config, const xhttp1exchangeconfig* exchange,
    const XL6XhttpStreamHandlers* handlers, const XL6XhttpCallbackOwner* owner, xhttp1call** output)
{
    return beginStreamCall(slot, request, config, exchange, handlers, owner, output, false);
}

int xl6XhttpStreamCallTls(XL6XhttpUpgradeSlot* slot, const xhttprequest* request,
    const xhttp1callconfig* config, const xhttp1exchangeconfig* exchange,
    const XL6XhttpStreamHandlers* handlers, const XL6XhttpCallbackOwner* owner, xhttp1call** output)
{
    return beginStreamCall(slot, request, config, exchange, handlers, owner, output, true);
}

void xl6XhttpRollbackStreamCall(xhttp1call* call)
{
    if (call) {
        (void)xrtHttp1CallCancel(call);
        xrtHttp1CallDestroy(call);
    }
}

static bool dropStreamCall(void* raw)
{
    xrtHttp1CallDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpStreamCallPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-client.stream-call", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropStreamCall
};
