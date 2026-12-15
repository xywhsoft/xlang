#include "reference.h"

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
