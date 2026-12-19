#include "reference.h"
#include <string.h>

void xrpcSampleHeap(RpcSample* sample)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *sample = (RpcSample){0, snapshot.AllocCount, snapshot.ReallocCount};
}

int xrpcSampleReference(size_t count, int scenario, RpcSample* sample)
{
    xrpcpendingconfig config;
    if (!xrpcPendingConfigInit(&config)) return 0;
    config.MaxCalls = 16;
    xrpcpending* table = NULL;
    if (!xrpcPendingCreate(&config, &table)) return 0;
    const xstrview input = XRT_STR_LITERAL("12345.00e+8");
    const xstrview ids[] = {XRT_STR_LITERAL("42.00"), XRT_STR_LITERAL("42"), XRT_STR_LITERAL("43")};
    const xstrview raw = XRT_STR_LITERAL("42");
    const xstrview answer = XRT_STR_LITERAL("42.00");
    xrpcpendingresolution scratch[3];
    uint8 buffer[64];
    size_t expected = 0;
    bool ok = xrpcIdKeySize(input, NULL, &expected);
    RpcSample before;
    xrpcSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        size_t amount = 0;
        if (scenario == 0)
            ok = xrpcIdKeySize(input, NULL, &amount) && amount == expected;
        else if (scenario == 1)
            ok = xrpcIdKeyWrite(buffer, sizeof(buffer), input, NULL, &amount) && amount == expected;
        else if (scenario == 2) {
            xrpcpending* copy = NULL;
            ok = xrpcPendingCreate(&config, &copy);
            xrpcPendingDestroy(copy);
        } else {
            xrpcpendingtoken token;
            ok = xrpcPendingInsert(table, scenario == 5 ? ids[1] : raw, 123, NULL, &token) == XRPC_PENDING_OK;
            if (!ok) break;
            if (scenario == 3 || scenario == 5) {
                xrpcpendingcall call;
                ok = xrpcPendingTakeId(table, scenario == 5 ? ids[0] : answer, &call) == XRPC_PENDING_OK && call.Token.Serial == token.Serial;
            } else {
                ok = xrpcPendingTakeBatch(table, ids, 3, scratch) &&
                     scratch[0].Status == XRPC_PENDING_MATCHED && scratch[0].Call.Token.Serial == token.Serial &&
                     scratch[1].Status == XRPC_PENDING_REPEATED && scratch[2].Status == XRPC_PENDING_UNKNOWN;
            }
        }
    }
    double elapsed = xrtTimer() - start;
    xrpcSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xrpcPendingDestroy(table);
    return ok;
}

int xrpcSampleReceiveReference(size_t count, int scenario, RpcSample* sample)
{
    xrpcpendingconfig config;
    if (!xrpcPendingConfigInit(&config)) return 0;
    config.MaxCalls = 16;
    xrpcpending* table = NULL;
    if (!xrpcPendingCreate(&config, &table)) return 0;
    const xstrview input = XRT_STR_LITERAL("{\"jsonrpc\":\"2.0\",\"id\":42.0,\"result\":123456789}");
    const xstrview key = XRT_STR_LITERAL("42");
    const xstrview invalid = XRT_STR_LITERAL("[]");
    xrpcmessage scratch[3];
    xrpcpendingresolution output[3];
    xrpcresponses* current = NULL;
    xerror* diagnostic = NULL;
    bool ok = true;
    if (scenario == 2 || scenario == 4)
        ok = xrpcResponsesRead(input, NULL, scratch, 3, &current) == XRPC_RESPONSE_DONE;
    RpcSample before;
    xrpcSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        xrpcresponses* next = NULL;
        if (scenario == 0) {
            xrpcdocument doc;
            ok = xrpcDecode(input, NULL, scratch, 3, &doc) == XRPC_DECODE_DONE &&
                 doc.Count == 1 && scratch[0].Result.Kind == XRPC_VALUE_NUMBER;
        } else if (scenario == 1) {
            ok = xrpcResponsesRead(input, NULL, scratch, 3, &next) == XRPC_RESPONSE_DONE;
            xrpcResponsesRelease(current);
            current = next;
        } else if (scenario == 2) {
            xrpcresponseinfo info = {.Size = sizeof(info)};
            ok = xrpcResponsesRetain(current);
            if (ok) {
                ok = xrpcResponsesInfo(current, &info) && info.Count == 1;
                xrpcResponsesRelease(current);
            }
        } else if (scenario == 3) {
            xrpcpendingtoken token;
            xrpcreceiveinfo receipt = {.Size = sizeof(receipt)};
            ok = xrpcPendingInsert(table, key, 123, NULL, &token) == XRPC_PENDING_OK &&
                 xrpcReceive(table, input, NULL, scratch, 3, output, 3, &next, &receipt) == XRPC_RESPONSE_DONE &&
                 receipt.Matched == 1 && output[0].Call.Token.Serial == token.Serial;
            xrpcResponsesRelease(current);
            current = next;
        } else if (scenario == 4) {
            xrpcresponseinfo info = {.Size = sizeof(info)};
            ok = xrpcResponsesInfo(current, &info) && info.Count == 1 && info.Messages[0].Result.Raw.Size == 9 &&
                 !memcmp(info.Messages[0].Result.Raw.Data, "123456789", 9);
        } else {
            if (diagnostic) xrtErrorFree(diagnostic);
            ok = xrpcResponsesRead(invalid, NULL, scratch, 3, &next) == XRPC_RESPONSE_INVALID;
            diagnostic = xrtTakeError();
        }
    }
    double elapsed = xrtTimer() - start;
    xrpcSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xrpcResponsesRelease(current);
    if (diagnostic) xrtErrorFree(diagnostic);
    xrpcPendingDestroy(table);
    return ok;
}

int xrpcSampleEncodeReference(size_t count, int scenario, RpcSample* sample)
{
    const xstrview id = XRT_STR_LITERAL("1e999");
    const xstrview method = XRT_STR_LITERAL("add");
    const xstrview params = XRT_STR_LITERAL("[2,3]");
    const xstrview escaped = XRT_STR_LITERAL("echo\"\n\0");
    xrpcoutgoing pair[2] = {
        {.Kind = XRPC_MESSAGE_CALL, .Id = id, .Method = method, .Params = params},
        {.Kind = XRPC_MESSAGE_NOTIFICATION, .Method = escaped}
    };
    char out[256], small[1] = {'X'};
    size_t expected = 0, quoted = 0;
    if (!xrpcEncodeSize(pair, 1, false, NULL, &expected) ||
        !xrpcEncodeSize(pair + 1, 1, false, NULL, &quoted)) return 0;
    size_t both = expected + quoted + 3;
    bool ok = true;
    RpcSample before;
    xrpcSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        size_t n = 0;
        if (scenario == 0)
            ok = xrpcEncodeSize(pair, 1, false, NULL, &n) && n == expected;
        else if (scenario == 1)
            ok = xrpcEncodeWrite(out, sizeof(out), pair, 1, false, NULL, &n) && n == expected;
        else if (scenario == 2)
            ok = xrpcEncodeWrite(out, sizeof(out), pair + 1, 1, false, NULL, &n) && n == quoted;
        else if (scenario == 3)
            ok = xrpcEncodeSize(pair, 2, true, NULL, &n) && n == both;
        else if (scenario == 4)
            ok = xrpcEncodeWrite(out, sizeof(out), pair, 2, true, NULL, &n) && n == both;
        else {
            ok = !xrpcEncodeWrite(small, sizeof(small), pair, 1, false, NULL, &n) &&
                 xrtErrorCode(xrtGetError()) == XRPC_CODEC_CAPACITY;
            xrtClearError();
        }
    }
    double elapsed = xrtTimer() - start;
    xrpcSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok && small[0] == 'X';
}

static bool answer(const xrpcmessage* message, xrpcreply* reply, void* user)
{
    (void)message;
    return xrpcReplyResult(reply, *(const xstrview*)user);
}

static bool acceptItem(const xrpcoutgoing* item, bool batch, size_t bytes, void* user)
{
    (void)item; (void)batch; (void)user;
    return bytes > 0;
}

static bool writeItem(const xrpcoutgoing* item, bool batch, size_t bytes, void* user)
{
    (void)batch;
    size_t written = 0;
    return xrpcEncodeWrite(user, 128, item, 1, false, NULL, &written) && written == bytes;
}

static bool rejectItem(const xrpcoutgoing* item, bool batch, size_t bytes, void* user)
{
    (void)item; (void)batch; (void)bytes; (void)user;
    return false;
}

int xrpcSampleDispatchReference(size_t count, int scenario, RpcSample* sample)
{
#define ONE_CALL "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"m\"}"
    xstrview call = XRT_STR_LITERAL(ONE_CALL);
    xstrview note = XRT_STR_LITERAL("{\"jsonrpc\":\"2.0\",\"method\":\"m\"}");
    xstrview batch = XRT_STR_LITERAL("[" ONE_CALL "," ONE_CALL "]");
#undef ONE_CALL
    xstrview value = XRT_STR_LITERAL("true");
    char output[128];
    xrpcmessage scratch[2];
    xrpcdispatchinfo info = {.Size = sizeof(info)};
    bool ok = true;
    RpcSample before;
    xrpcSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 0)
            ok = xrpcDispatch(call, NULL, scratch, 2, NULL, NULL, acceptItem, NULL, &info);
        else if (scenario == 1)
            ok = xrpcDispatch(note, NULL, scratch, 2, answer, &value, acceptItem, NULL, &info);
        else if (scenario == 2)
            ok = xrpcDispatch(call, NULL, scratch, 2, answer, &value, acceptItem, NULL, &info);
        else if (scenario == 3)
            ok = xrpcDispatch(call, NULL, scratch, 2, answer, &value, writeItem, output, &info);
        else if (scenario == 4)
            ok = xrpcDispatch(batch, NULL, scratch, 2, answer, &value, acceptItem, NULL, &info);
        else if (scenario == 5) {
            ok = !xrpcDispatch(call, NULL, scratch, 2, answer, &value, rejectItem, NULL, &info) &&
                 xrtErrorCode(xrtGetError()) == XRPC_DISPATCH_SINK;
            xrtClearError();
        } else {
            xrpcmessage* fresh = xrtMalloc(sizeof(scratch));
            ok = fresh != NULL;
            xrtFree(fresh);
        }
    }
    double elapsed = xrtTimer() - start;
    xrpcSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok && info.Replies == (scenario == 4 ? 2u : ((scenario == 1 || scenario >= 5) ? 0u : 1u));
}

int xrpcSampleCallReference(size_t count, int scenario, RpcSample* sample)
{
    xstrview raw = XRT_STR_LITERAL("[{\"jsonrpc\":\"2.0\",\"id\":7,\"result\":true}]");
    xrpcmessage scratch[1];
    xrpcresponses* replies = NULL;
    xrpccallconfig config;
    if (!xrpcCallConfigInit(&config)) return 0;
    config.Timeout = XRT_WAIT_FOREVER;
    if (xrpcResponsesRead(raw, NULL, scratch, 1, &replies) != XRPC_RESPONSE_DONE) return 0;
    xrpccall *idle = NULL, *ready = NULL;
    xfuture *pending = NULL, *done = NULL;
    const size_t indices[] = {SIZE_MAX, 0};
    bool ok = xrpcCallCreate(&config, &idle, &pending) && xrpcCallCreate(&config, &ready, &done) &&
              xrpcCallFinish(ready, XRPC_CALL_OK, replies, 0, NULL) == XRPC_CALL_FINISHED;
    RpcSample before;
    xrpcSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 0)
            ok = xrpcCallPoll(idle) == XRPC_CALL_PENDING;
        else if (scenario == 1)
            ok = xrtFutureState(pending) == XFUTURE_PENDING;
        else if (scenario == 2) {
            const xrpccallresult* r = xrtFutureValue(done);
            ok = r && r->Status == XRPC_CALL_OK && r->Delivery == XRPC_REPLIED && r->Index == 0 &&
                 r->Responses && !r->Cause;
        } else if (scenario == 3) {
            const xrpccallresult* r = xrtFutureValue(done);
            ok = r && r->Responses && xrpcResponsesRetain(r->Responses);
            if (ok) xrpcResponsesRelease(r->Responses);
        } else if (scenario == 8) {
            ok = xrpcCallFinish(idle, XRPC_CALL_OK, NULL, 0, NULL) == XRPC_CALL_FINISH_ERROR &&
                 xrtErrorCode(xrtGetError()) == XRPC_CALL_ARGUMENT;
            xrtClearError();
        } else {
            xrpccall* producer = NULL;
            xfuture* future = NULL;
            ok = scenario == 6 ? xrpcBatchCallCreate(&config, 2, &producer, &future)
                               : xrpcCallCreate(&config, &producer, &future);
            if (ok && scenario == 5)
                ok = xrpcCallMarkSent(producer) &&
                     xrpcCallFinish(producer, XRPC_CALL_NOTIFY_DONE, NULL, 0, NULL) == XRPC_CALL_FINISHED;
            else if (ok && scenario == 6)
                ok = xrpcBatchCallFinish(producer, replies, indices, 2, NULL) == XRPC_CALL_FINISHED;
            else if (ok && scenario == 7)
                ok = xrtFutureCancel(future) && xrpcCallPoll(producer) == XRPC_CALL_FINISHED;
            ok = xrpcCallDestroy(producer) && ok;
            xrtFutureDestroy(future);
        }
    }
    double elapsed = xrtTimer() - start;
    xrpcSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    ok = xrpcCallDestroy(idle) && xrpcCallDestroy(ready) && ok;
    xrtFutureDestroy(pending);
    xrtFutureDestroy(done);
    xrpcResponsesRelease(replies);
    return ok;
}

static bool receiveJob(uint64 token, xstrview input, xbytesview context, const xrpcdocument* document,
                       const xrpcmessage* messages, void* user)
{
    (void)input; (void)context; (void)document; (void)messages;
    *(uint64*)user = token;
    return true;
}

static bool sendNext(xrpcduplex* endpoint, xrpcduplexoutput** output)
{
    uint64 token = 0;
    return xrpcDuplexStep(endpoint) && xrpcDuplexNext(endpoint, output, &token) == 1 &&
           xrpcDuplexStarted(endpoint, token) && xrpcDuplexSent(endpoint, token);
}

int xrpcSampleDuplexReference(size_t count, int scenario, RpcSample* sample)
{
    xrpcduplexconfig config;
    if (!xrpcDuplexConfigInit(&config)) return 0;
    config.MaxOperations = 4;
    config.MaxIncoming = 2;
    config.MaxPendingCalls = 4;
    config.Response.Decode.MaxMessages = 4;
    xstrview method = XRT_STR_LITERAL("n");
    xstrview params = XRT_STR_LITERAL("[1]");
    xstrview input = XRT_STR_LITERAL("{\"jsonrpc\":\"2.0\",\"method\":\"n\",\"params\":[1]}");
    xrpcduplexitem items[2] = {{true, method, params}, {true, method, params}};
    xrpcduplex* endpoint = NULL;
    xrpcduplex* host = NULL;
    if (!xrpcDuplexCreate(&config, &endpoint)) return 0;
    uint64 job = 0;
    xrpcduplexconfig serving = config;
    serving.OnRequest = receiveJob;
    serving.User = &job;
    xfuture* seed = NULL;
    xrpcduplexoutput* held = NULL;
    bool ok = xrpcDuplexCreate(&serving, &host) &&
        xrpcDuplexNotify(endpoint, method, params, XRT_WAIT_FOREVER, &seed) == XRPC_DUPLEX_ACCEPTED &&
        sendNext(endpoint, &held);
    xrtFutureDestroy(seed);
    RpcSample before;
    xrpcSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 0)
            ok = xrpcDuplexStep(endpoint);
        else if (scenario == 1) {
            xrpcduplexinfo info = {.Size = sizeof(info)};
            ok = xrpcDuplexInfo(endpoint, &info) && info.Operations == 0 && info.Outputs == 1;
        } else if (scenario == 2) {
            xstrview wire = xrpcDuplexOutputWire(held);
            ok = wire.Size == input.Size && !memcmp(wire.Data, input.Data, input.Size);
        } else if (scenario == 3) {
            ok = xrpcDuplexOutputRetain(held);
            if (ok) xrpcDuplexOutputRelease(held);
        } else if (scenario <= 6) {
            xfuture* future = NULL;
            xrpcduplexoutput* output = NULL;
            int status = scenario == 6 ? xrpcDuplexBatch(endpoint, items, 2, XRT_WAIT_FOREVER, &future)
                                       : xrpcDuplexNotify(endpoint, method, params, XRT_WAIT_FOREVER, &future);
            ok = status == XRPC_DUPLEX_ACCEPTED && sendNext(endpoint, &output) && xrtFutureDone(future);
            xrpcDuplexOutputRelease(output);
            xrtFutureDestroy(future);
        } else if (scenario == 7)
            ok = xrpcDuplexReceive(host, input, (xbytesview){0}) == XRPC_DUPLEX_ACCEPTED &&
                 xrpcDuplexReply(host, job, (xstrview){0}) == XRPC_DUPLEX_ACCEPTED;
        else if (scenario == 8) {
            ok = !xrpcDuplexClose(endpoint, XRPC_CALL_OK) && xrtErrorCode(xrtGetError()) == XRPC_DUPLEX_ARGUMENT;
            xrtClearError();
        } else {
            xrpcduplex* fresh = NULL;
            ok = xrpcDuplexCreate(&config, &fresh) && xrpcDuplexClose(fresh, XRPC_CALL_CLOSED) && xrpcDuplexDestroy(fresh);
        }
    }
    double elapsed = xrtTimer() - start;
    xrpcSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xrpcDuplexOutputRelease(held);
    return xrpcDuplexClose(endpoint, XRPC_CALL_CLOSED) && xrpcDuplexDestroy(endpoint) &&
           xrpcDuplexClose(host, XRPC_CALL_CLOSED) && xrpcDuplexDestroy(host) && ok;
}

int xrpcSampleMethodsReference(size_t count, int scenario, RpcSample* sample)
{
    xstrview value = XRT_STR_LITERAL("true");
    xrpcmethod entries[] = {
        {XRT_STR_LITERAL("status"), answer, &value},
        {XRT_STR_LITERAL("ping"), answer, &value}
    };
    xrpcmethodsconfig config;
    xrpcmethods* methods = NULL;
    if (!xrpcMethodsConfigInit(&config) || !xrpcMethodsCreate(entries, 2, &config, &methods)) return 0;
    xstrview name = XRT_STR_LITERAL("\"p\\u0069ng\"");
    xstrview miss = XRT_STR_LITERAL("\"Ping\"");
    xstrview call = XRT_STR_LITERAL("{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"p\\u0069ng\"}");
    xrpcmessage scratch[1];
    xrpcdispatchinfo info = {.Size = sizeof(info)};
    bool ok = true;
    RpcSample before;
    xrpcSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 0) {
            xrpcmethods* copy = NULL;
            ok = xrpcMethodsCreate(entries, 2, &config, &copy);
            xrpcMethodsRelease(copy);
        } else if (scenario == 1) {
            xrpcmethod result;
            ok = xrpcMethodsFind(methods, name, &result) == XRPC_METHODS_FOUND && result.Name.Size == 4;
        } else if (scenario == 2) {
            xrpcmethod result;
            ok = xrpcMethodsFind(methods, miss, &result) == XRPC_METHODS_NOT_FOUND;
        } else if (scenario == 3) {
            ok = xrpcMethodsRetain(methods);
            if (ok) xrpcMethodsRelease(methods);
        } else if (scenario == 4) {
            ok = xrpcDispatch(call, NULL, scratch, 1, xrpcMethodsCall, methods, acceptItem, NULL, &info);
        } else {
            xrpcmethodsinfo sizes = {.Size = sizeof(sizes)};
            ok = xrpcMethodsInfo(methods, &sizes) && sizes.Methods == 2;
        }
    }
    double elapsed = xrtTimer() - start;
    xrpcSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xrpcMethodsRelease(methods);
    return ok && (scenario != 4 || info.Replies == 1);
}
