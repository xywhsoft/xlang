#include "reference.h"

void xsmtpSampleHeap(SmtpSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (SmtpSample){0, stats.AllocCount, stats.ReallocCount};
}

int xsmtpReference(size_t count, int scenario, SmtpSample* sample)
{
    const xstrview reply = {"250 12 4096", 11}, first = {"250-first", 9}, path = {"reader@example.org", 18};
    const xstrview cap = {"SIZE 4000", 9}, verb = {"NOOP", 4}, args = {"42", 2};
    const xstrview name = {"SIZE", 4}, invalid = {"600 no", 6};
    char buf[] = "250 12 4096";
    xsmtpcapabilityview field;
    if (!xrtSmtpCapabilityParse(cap, &field)) return 0;
    bool ok = true;
    SmtpSample before;
    xsmtpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0 || scenario == 1) {
            xsmtpreplyline line;
            xstrview v = scenario ? (xstrview){buf, 11} : reply;
            ok = xrtSmtpReplyLineParse(v, &line) && line.Code == 250 && line.Text.Data == v.Data + 4 && line.Text.Size == 7;
        } else if (scenario == 2) {
            xsmtpreplyparser state;
            xsmtpreplyline head, tail;
            ok = xrtSmtpReplyParserInit(&state, 0) && xrtSmtpReplyRead(&state, first, &head) &&
                 xrtSmtpReplyRead(&state, reply, &tail) && head.Continued && tail.Code == 250 && state.Done && state.Lines == 2;
        } else if (scenario == 3) {
            xsmtpcapabilityview parsed;
            ok = xrtSmtpCapabilityParse(cap, &parsed) && parsed.Name.Size == 4 && parsed.Parameters.Data == cap.Data + 5;
        } else if (scenario == 4) {
            uint64 bits = 0, size = 0;
            ok = xrtSmtpCapabilityAdd(&field, &bits, &size) && bits == XSMTP_CAP_SIZE && size == 4000;
        } else if (scenario == 5) {
            ok = xrtSmtpPathValid(path, false);
        } else if (scenario == 6) {
            ok = xrtSmtpCapability(name) == XSMTP_CAP_SIZE;
        } else if (scenario == 7 || scenario == 8) {
            size_t length;
            char* output = xrtSmtpCommand(verb, args, &length);
            ok = output && length == 9;
            xrtFree(output);
        } else {
            xsmtpreplyline one;
            ok = !xrtSmtpReplyLineParse(invalid, &one) && xrtGetError() &&
                 xrtErrorCode(xrtGetError()) == XMAIL_ERROR_PROTOCOL;
            xrtClearError();
        }
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    xsmtpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xsmtpBufferReference(size_t count, bool query, SmtpSample* sample)
{
    const xstrview verb = {"NOOP", 4}, arguments = {"42", 2};
    char storage[64];
    char* output = query ? NULL : storage;
    size_t capacity = query ? 0 : sizeof(storage);
    SmtpSample before, after;
    xsmtpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        size_t length = 0;
        if (!xrtSmtpCommandWrite(verb, arguments, output, capacity, &length) || length != 9) return 0;
    }
    sample->Elapsed = xrtTimer() - start;
    xsmtpSampleHeap(&after);
    sample->Allocations = after.Allocations - before.Allocations;
    sample->Reallocations = after.Reallocations - before.Reallocations;
    return 1;
}
