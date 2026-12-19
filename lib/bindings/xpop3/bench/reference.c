#include "reference.h"

void xpop3SampleHeap(Pop3Sample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (Pop3Sample){0, stats.AllocCount, stats.ReallocCount};
}

int xpop3Reference(size_t count, int scenario, Pop3Sample* sample)
{
    const xstrview reply = {"+OK 12 4096", 11}, item = {"3 1024", 6}, uid = {"4 example", 9};
    const xstrview cap = {"X-V2 123", 8}, verb = {"LIST", 4}, args = {"42", 2};
    const xstrview name = {"UIDL", 4}, invalid = {"0 42", 4};
    char buf[] = "+OK 12 4096";
    bool ok = true;
    Pop3Sample before;
    xpop3SampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0 || scenario == 1) {
            xpop3replyview line;
            xstrview v = scenario ? (xstrview){buf, 11} : reply;
            ok = xrtPop3ReplyParse(v, &line) && line.Ok && line.Text.Data == v.Data + 4 && line.Text.Size == 7;
        } else if (scenario == 2) {
            xpop3stat totals;
            ok = xrtPop3StatParse(reply, &totals) && totals.Messages == 12 && totals.Bytes == 4096;
        } else if (scenario == 3) {
            xpop3listview one;
            ok = xrtPop3ListParse(item, &one) && one.Message == 3 && one.Bytes == 1024;
        } else if (scenario == 4) {
            xpop3uidlview id;
            ok = xrtPop3UidlParse(uid, &id) && id.Message == 4 && id.Id.Data == uid.Data + 2 && id.Id.Size == 7;
        } else if (scenario == 5) {
            xpop3capabilityview field;
            ok = xrtPop3CapabilityParse(cap, &field) && field.Name.Size == 4 && field.Parameters.Data == cap.Data + 5;
        } else if (scenario == 6) {
            ok = xrtPop3Capability(name) == XPOP3_CAP_UIDL;
        } else if (scenario == 7 || scenario == 8) {
            size_t length;
            char* output = xrtPop3Command(verb, args, &length);
            ok = output && length == 9;
            xrtFree(output);
        } else {
            xpop3listview one;
            ok = !xrtPop3ListParse(invalid, &one) && xrtGetError() &&
                 xrtErrorCode(xrtGetError()) == XMAIL_ERROR_PROTOCOL;
            xrtClearError();
        }
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    xpop3SampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xpop3BufferReference(size_t count, bool query, Pop3Sample* sample)
{
    const xstrview verb = {"LIST", 4}, arguments = {"42", 2};
    char storage[64];
    char* output = query ? NULL : storage;
    size_t capacity = query ? 0 : sizeof(storage);
    Pop3Sample before, after;
    xpop3SampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        size_t length = 0;
        if (!xrtPop3CommandWrite(verb, arguments, output, capacity, &length) || length != 9) return 0;
    }
    sample->Elapsed = xrtTimer() - start;
    xpop3SampleHeap(&after);
    sample->Allocations = after.Allocations - before.Allocations;
    sample->Reallocations = after.Reallocations - before.Reallocations;
    return 1;
}

/* The same loopback peer handles the handwritten and language runs. Keep
 * setup, name resolution, login and shutdown outside the timed STAT region. */
int xpop3SessionReference(size_t count, uint16 port, Pop3Sample* sample)
{
    xnetengineconfig options;
    xrtNetEngineConfigInit(&options);
    options.Workers = 2;
    xnetengine* engine = xrtNetEngineCreate(&options);
    if (!engine) return 0;
    xnetresolver* resolver = NULL;
    xpop3client* client = NULL;
    bool passed = false;
    if (!xrtNetEngineStart(engine)) goto done;
    resolver = xrtNetResolverCreate(NULL);
    if (!resolver) goto done;
    xpop3clientconfig cfg;
    xrtPop3ClientConfigInit(&cfg);
    cfg.Net.Engine = engine;
    cfg.Net.Resolver = resolver;
    cfg.Net.Host = "127.0.0.1";
    cfg.Net.Port = port;
    cfg.ReadCapabilities = false;
    client = xrtPop3ClientOpen(&cfg, 15000, NULL);
    if (!client || !xrtPop3ClientLogin(client, (xstrview)XRT_STR_LITERAL("local"),
            (xstrview)XRT_STR_LITERAL("example"), true, 15000, NULL)) goto done;
    Pop3Sample before;
    xpop3SampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xpop3stat totals;
        if (!xrtPop3ClientStat(client, &totals, 15000, NULL) ||
            totals.Messages != 2 || totals.Bytes != 4096) goto done;
    }
    double elapsed = xrtTimer() - start;
    xpop3SampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    passed = xrtPop3ClientQuit(client, 15000, NULL);
done:
    if (client) xrtPop3ClientDestroy(client);
    if (resolver && !xrtNetResolverDestroy(resolver)) passed = false;
    if (!xrtNetEngineDestroy(engine)) passed = false;
    return passed;
}

int xpop3SettingsReference(size_t count, bool validate, Pop3Sample* sample)
{
    xpop3authconfig auth;
    xrtPop3AuthConfigInit(&auth);
    auth.Username = (xstrview)XRT_STR_LITERAL("demo");
    auth.Secret = (xstrview)XRT_STR_LITERAL("sample");
    Pop3Sample before;
    xpop3SampleHeap(&before);
    double start = xrtTimer();
    if (validate) {
        for (size_t i = 0; i < count; ++i)
            if (!xrtPop3AuthConfigValid(&auth)) return 0;
    } else {
        for (size_t i = 0; i < count; ++i) {
            xpop3clientconfig cfg;
            xrtPop3ClientConfigInit(&cfg);
            if (cfg.Net.Port != 110 || !cfg.ReadCapabilities) return 0;
        }
    }
    double elapsed = xrtTimer() - start;
    xpop3SampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}
