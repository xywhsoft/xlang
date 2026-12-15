#include "reference.h"

void ximapSampleHeap(ImapSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (ImapSample){0, stats.AllocCount, stats.ReallocCount};
}

int ximapReference(size_t count, int scenario, ImapSample* sample)
{
    const xstrview reply = {"A OK ready", 10}, marker = {"~{12+}", 6}, code = {"[UIDNEXT 42] ok", 15};
    const xstrview message = {"23 EXISTS", 9}, words = {"IDLE MOVE", 9}, atom = {"EXISTS", 6};
    const xstrview numbers = {"1,3:9,*", 7}, name = {"IDLE", 4}, invalid = {"A UNKNOWN", 9};
    const xstrview tag = {"A", 1}, verb = {"NOOP", 4}, args = {"42", 2};
    char buf[] = "A OK ready";
    bool ok = true;
    ImapSample before;
    ximapSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0 || scenario == 1) {
            ximapresponseview line;
            xstrview v = scenario ? (xstrview){buf, 10} : reply;
            ok = xrtImapResponseParse(v, &line) && line.Status == XIMAP_STATUS_OK &&
                 line.Text.Data == v.Data + 5 && line.Text.Size == 5;
        } else if (scenario == 2) {
            ximapliteralview v;
            ok = xrtImapLiteralParse(marker, &v) == XMAIL_NEXT_ITEM && v.Size == 12 && v.Binary && v.NonSynchronizing;
        } else if (scenario == 3) {
            ximapcodeview v;
            ok = xrtImapCodeParse(code, &v) == XMAIL_NEXT_ITEM && v.Arguments.Size == 2 && v.Text.Size == 2;
        } else if (scenario == 4) {
            ximapnumberview v;
            ok = xrtImapNumberParse(message, &v) == XMAIL_NEXT_ITEM && v.Number == 23 && v.Name.Size == 6;
        } else if (scenario == 5) {
            ximapnumberview v;
            ok = xrtImapNumberParse(words, &v) == XMAIL_NEXT_END;
        } else if (scenario == 6) {
            ximapatomcursor cursor;
            xstrview first, second, blank;
            ok = xrtImapAtomCursorInit(&cursor, words) &&
                 xrtImapAtomNext(&cursor, &first) == XMAIL_NEXT_ITEM &&
                 xrtImapAtomNext(&cursor, &second) == XMAIL_NEXT_ITEM &&
                 xrtImapAtomNext(&cursor, &blank) == XMAIL_NEXT_END &&
                 first.Size == 4 && second.Size == 4 && cursor.Done;
        } else if (scenario == 7) {
            ok = xrtImapAtomValid(atom);
        } else if (scenario == 8) {
            ok = xrtImapSequenceSetValid(numbers);
        } else if (scenario == 9) {
            ok = xrtImapCapability(name) == XIMAP_CAP_IDLE;
        } else if (scenario == 10 || scenario == 11 || scenario == 12) {
            size_t length;
            char* output = scenario == 10 ? xrtImapQuote(args, &length) : xrtImapCommand(tag, verb, args, 0, &length);
            ok = output && length == (scenario == 10 ? 4u : 11u);
            xrtFree(output);
        } else {
            ximapresponseview one;
            ok = !xrtImapResponseParse(invalid, &one) && xrtGetError() &&
                 xrtErrorCode(xrtGetError()) == XMAIL_ERROR_PROTOCOL;
            xrtClearError();
        }
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    ximapSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}
