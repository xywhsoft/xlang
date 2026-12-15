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
