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
    const xstrview dataLine = {"42", 2};
    const xstrview mailbox = {"STATUS INBOX (MESSAGES 9)", 25};
    const xstrview search = {"SEARCH 42", 9};
    const xstrview esearch = {"ESEARCH UID COUNT 9", 19};
    const xstrview head = {"7 FETCH (BODY[] {3}", 19};
    const xstrview tail = {" UID 42)", 8};
    const xstrview body = {"(\"TEXT\" \"PLAIN\" (\"CHARSET\" \"UTF-8\") NIL NIL \"8BIT\" 20 2)", 56};
    const xstrview multi = {"((\"TEXT\" \"PLAIN\" NIL NIL NIL \"7BIT\" 5 1) (\"APPLICATION\" \"OCTET-STREAM\" NIL NIL NIL \"BASE64\" 10) \"MIXED\" (\"BOUNDARY\" \"b\") (\"ATTACHMENT\" (\"FILENAME\" \"x.bin\")) (\"en\" \"zh\") NIL 99 (\"x\"))", 182};
    const xstrview badBody = {"(\"TEXT\")", 8};
    char mutableBody[] = "(\"TEXT\" \"PLAIN\" (\"CHARSET\" \"UTF-8\") NIL NIL \"8BIT\" 20 2)";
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
        } else if (scenario == 13) {
            ximapresponseview one;
            ok = !xrtImapResponseParse(invalid, &one) && xrtGetError() &&
                 xrtErrorCode(xrtGetError()) == XMAIL_ERROR_PROTOCOL;
            xrtClearError();
        } else if (scenario == 14) {
            ximapdatacursor state;
            ximapdataview item;
            ok = xrtImapDataCursorInit(&state, dataLine) && xrtImapDataNext(&state, &item) == XMAIL_NEXT_ITEM &&
                 item.Number == 42 && state.Position == 2;
        } else if (scenario == 15) {
            ximapmailboxstatusview parsed;
            ximapstatuscursor state;
            ximapstatusitem item;
            ok = xrtImapStatusParse(mailbox, &parsed) && xrtImapStatusCursorInit(&state, &parsed) &&
                 xrtImapStatusNext(&state, &item) == XMAIL_NEXT_ITEM && item.Value.Number == 9 && item.Name.Size == 8;
        } else if (scenario == 16) {
            ximapsearchcursor state;
            ximapsearchitem item;
            ok = xrtImapSearchCursorInit(&state, search) && xrtImapSearchNext(&state, &item) == XMAIL_NEXT_ITEM &&
                 item.Number == 42;
        } else if (scenario == 17) {
            ximapesearchview parsed;
            ximapesearchcursor state;
            ximapesearchitem item;
            ok = xrtImapESearchParse(esearch, &parsed) && xrtImapESearchCursorInit(&state, &parsed) &&
                 xrtImapESearchNext(&state, &item) == XMAIL_NEXT_ITEM && item.Value.Number == 9 && parsed.Uid;
        } else if (scenario == 18) {
            ximapfetchview parsed;
            ximapfetchcursor state;
            ximapfetchitem literal, uid, empty;
            ok = xrtImapFetchParse(head, &parsed) && xrtImapFetchCursorInit(&state, &parsed) &&
                 xrtImapFetchNext(&state, &literal) == XMAIL_NEXT_ITEM && literal.Value.LiteralSize == 3 &&
                 xrtImapFetchCursorContinue(&state, tail) && xrtImapFetchNext(&state, &uid) == XMAIL_NEXT_ITEM &&
                 uid.Value.Number == 42 && xrtImapFetchNext(&state, &empty) == XMAIL_NEXT_END && state.Done;
        } else if (scenario == 19 || scenario == 20) {
            ximapbodyview parsed;
            xstrview input = scenario == 19 ? body : (xstrview){mutableBody, sizeof(mutableBody) - 1};
            ok = xrtImapBodyParse(input, &parsed) && parsed.Octets == 20 && parsed.Lines == 2;
        } else if (scenario == 21) {
            ximapbodyview parsed, first, second;
            ximapbodycursor state;
            ok = xrtImapBodyParse(multi, &parsed) && xrtImapBodyChildCursorInit(&state, &parsed) &&
                 xrtImapBodyChildNext(&state, &first) == XMAIL_NEXT_ITEM && first.Lines == 1 &&
                 xrtImapBodyChildNext(&state, &second) == XMAIL_NEXT_ITEM && second.Octets == 10 && state.Remaining == 0;
        } else if (scenario == 22) {
            ximapbodyview parsed;
            ximapbodyparamcursor state;
            ximapbodyparam item;
            ok = xrtImapBodyParse(body, &parsed) && xrtImapBodyParamCursorInit(&state, &parsed.Parameters) &&
                 xrtImapBodyParamNext(&state, &item) == XMAIL_NEXT_ITEM &&
                 item.Name.Value.Size == 7 && item.Value.Value.Size == 5;
        } else {
            ximapbodyview parsed;
            ok = !xrtImapBodyParse(badBody, &parsed) && xrtGetError() &&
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

int ximapBufferReference(size_t count, bool query, ImapSample* sample)
{
    const xstrview verb = {"SELECT", 6}, arguments = {"INBOX", 5};
    const xstrview tag = {"A1", 2};
    char storage[64];
    char* output = query ? NULL : storage;
    size_t capacity = query ? 0 : sizeof(storage);
    ImapSample before, after;
    ximapSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        size_t length = 0;
        if (!xrtImapCommandWrite(tag, verb, arguments, 0, output, capacity, &length) || length != 17) return 0;
    }
    sample->Elapsed = xrtTimer() - start;
    ximapSampleHeap(&after);
    sample->Allocations = after.Allocations - before.Allocations;
    sample->Reallocations = after.Reallocations - before.Reallocations;
    return 1;
}
