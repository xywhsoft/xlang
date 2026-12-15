#include "reference.h"
#include <string.h>

void xtpSampleHeap(XtpSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (XtpSample){0, stats.AllocCount, stats.ReallocCount};
}

static xtpflow receiveFrame(xtpreader* reader, const xtpframeview* frame, void* user)
{
    (void)reader;
    (void)user;
    return xtpCommandIsName(&frame->Command, (xstrview){"post", 4}) ? XTP_FLOW_ACCEPT : XTP_FLOW_STOP;
}

static xtpflow receiveCommand(xtpreader* reader, const xtpframeview* frame, void* user)
{
    (void)reader;
    return xtpCommandIsName(&frame->Command, *(const xstrview*)user) ? XTP_FLOW_ACCEPT : XTP_FLOW_STOP;
}

static int measureReader(size_t count, int scenario, xbytesview data, XtpSample* sample)
{
    xtpreaderconfig config;
    xtpReaderConfigInit(&config);
    xtpreaderevents events = {.Frame = receiveFrame};
    xtpreader* reader = NULL;
    xstrview command = {"post", 4};
    void* query = NULL;
    if (scenario == 12 || scenario == 13) {
        query = &command;
        events.Frame = receiveCommand;
        scenario -= 3;
    }
    if (scenario != 8 && scenario != 14 && xtpReaderCreate(&config, &events, query, &reader) != XTP_OK) return 0;
    XtpSample before;
    xtpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xtpreadprogress p;
        if (scenario == 14) {
            xtpreader* prepared = NULL;
            xstrview name = {"post", 4};
            xtpreaderevents hooks = {.Frame = receiveCommand};
            if (xtpReaderCreate(&config, &hooks, &name, &prepared) != XTP_OK ||
                xtpReaderDestroy(prepared) != XTP_OK) return 0;
        } else if (scenario == 8) {
            xtpreader* instance = NULL;
            if (xtpReaderCreate(&config, &events, NULL, &instance) != XTP_OK ||
                xtpReaderDestroy(instance) != XTP_OK) return 0;
        } else if (scenario == 9) {
            if (xtpReaderInput(reader, data, false, 1, &p) != XTP_OK || p.Used != 58 || p.Frames != 1) goto fail;
        } else if (scenario == 10) {
            if (xtpReaderInput(reader, (xbytesview){data.Data, 1}, false, 1, &p) != XTP_MORE || p.Used != 1)
                goto fail;
            if (xtpReaderInput(reader, (xbytesview){data.Data + p.Used, 57}, false, 1, &p) != XTP_OK ||
                p.Used != 57 || p.Frames != 1) goto fail;
        } else if (scenario == 11) {
            uint64_t due;
            if (xtpReaderDrive(reader, 1, &due) != XTP_OK || due) goto fail;
        } else goto fail;
    }
    double elapsed = xrtTimer() - start;
    xtpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return !reader || xtpReaderDestroy(reader) == XTP_OK;
fail:
    xtpReaderDestroy(reader);
    return 0;
}

static xtpdecision receiveMessage(xtpsession* s, const xtpmessageview* item, void* user)
{
    (void)s;
    (void)user;
    return item->Type == XTP_NOTIFY ? xtpAccept() : xtpBusy();
}

static xtpdecision findParam(xtpsession* s, const xtpmessageview* item, void* user)
{
    (void)s;
    (void)user;
    xbytesview value;
    if (xtpParamFind(&item->Params, (xstrview){"z", 1}, &value) != XTP_PARAM_FOUND || value.Size != 3)
        return xtpPause();
    return xtpAccept();
}

static xtpdecision replyWithTable(xtpsession* s, const xtpmessageview* item, void* user)
{
    xtpresponse response = {17, xtpTable(user, 2), {(const uint8_t*)"hi", 2}};
    return xtpReply(s, item->Request, &response, 1) == XTP_OK ? xtpAccept() : xtpPause();
}

static xtpresult writeOffer(void* user, const xtpoutput* offer, size_t* accepted)
{
    (void)user;
    *accepted = offer->Data.Size;
    return XTP_OK;
}

static int measurePolicy(size_t count, int scenario, XtpSample* sample)
{
    XtpSample before;
    xtpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xtlspolicy policy;
        xtpTlsPolicyInit(&policy, false);
        if (scenario == 23) {
            if (policy.CipherCount != 2 || policy.Ciphers[0] != XTLS_CHACHA20_POLY1305_SHA256) return 0;
        } else {
            xtlscontextconfig config;
            xrtTlsContextConfigInit(&config);
            config.Policy = &policy;
            xtlscontext* context = xrtTlsContextCreate(&config);
            if (!context) return 0;
            const xtlspolicy* actual = xrtTlsContextPolicy(context);
            bool ok = actual && actual->CipherCount == 2 && actual->Ciphers[0] == XTLS_CHACHA20_POLY1305_SHA256;
            xrtTlsContextRelease(context);
            if (!ok) return 0;
        }
    }
    double elapsed = xrtTimer() - start;
    xtpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

/* Both paths receive a promoted in-memory carrier from the same fixture.
 * No packet polling inside the measurement. Count fits the flow-control window. */
int xtpReferenceRudp(const XL6RudpSession* transport, size_t count, XtpSample* sample)
{
    xtpevents events = {.OnMessage = receiveMessage};
    xtplane lane = {1, XTP_INPUT_STREAM, true, 0};
    xtpbinding binding = {&lane, 1, true, false, NULL};
    xtpsession* s = NULL;
    uint64_t id = 0;
    if (xtpCreate(NULL, &events, NULL, &s) != XTP_OK) return 0;
    if (xtpBind(s, &binding, 1, &id) != XTP_OK || id != 1) goto fail;
    xtpmessage message = {XTP_NOTIFY, xtpCmdID(7), xtpTable(NULL, 0), {(const uint8_t*)"hi", 2}};
    xtpsubmitoptions option = {.LaneID = 1};
    XtpSample before;
    xtpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xtpoperationtoken op;
        xtpwriteprogress p;
        xtpxrudpwriter writer = {transport->Native, 0, 0, 1};
        if (xtpSubmit(s, &message, &option, 1, &op) != XTP_OK ||
            xtpDrain(s, 1, xtpXrudpWrite, &writer, NULL, 1, &p) != XTP_OK ||
            p.Bytes != 34 || p.Frames != 1) goto fail;
    }
    double elapsed = xrtTimer() - start;
    xtpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xtpinfo info;
    if (xtpInfo(s, &info) != XTP_OK || info.Completed != count) goto fail;
    return xtpClose(s, 1) == XTP_CLOSED && xtpDestroy(s) == XTP_OK;
fail:
    while (xtpClose(s, 1) == XTP_AGAIN) {}
    xtpDestroy(s);
    return 0;
}

static int measureSession(size_t count, int scenario, xbytesview input, XtpSample* sample)
{
    xtpconfig config;
    xtpConfigInit(&config);
    xbytesview values[] = {{(const uint8_t*)"\0ab", 3}, {NULL, 0}};
    xtpfield fields[] = {{{"z", 1}, values[0]}, {{"aa", 2}, values[1]}};
    xtpevents events = {.OnMessage = receiveMessage};
    uint8_t request[32];
    if (scenario == 29) events.OnMessage = findParam;
    xtppacket packet = {.Type = XTP_REQUEST, .Command = xtpCmdID(7)};
    if (scenario == 30) events.OnMessage = replyWithTable;
    xtplane lane = {1, XTP_INPUT_STREAM, true, 0};
    if (scenario == 22) {
        lane.Mode = XTP_INPUT_RECORD;
        lane.RecordLimit = config.MaxResponseBytes;
    }
    xtpbinding binding = {&lane, 1, false, true, NULL};
    xtpsession* s = NULL;
    uint64_t id = 0;
    if (scenario != 15 && xtpCreate(&config, &events, scenario == 30 ? fields : NULL, &s) != XTP_OK) return 0;
    if (s && scenario != 16 && (xtpBind(s, &binding, 1, &id) != XTP_OK || id != 1)) goto fail;
    xtpmessage message = {XTP_NOTIFY, xtpCmdID(7), xtpTable(NULL, 0), {(const uint8_t*)"hi", 2}};
    xtpsubmitoptions option = {.LaneID = 1};
    if (scenario == 27) message.Params = xtpArray(values, 2);
    if (scenario == 28) message.Params = xtpTable(fields, 2);
    xtpmessage messages[2] = {message, message};
    if (scenario == 35) {
        messages[0].Params = xtpArray(values, 1);
        messages[1].Params = xtpTable(fields, 1);
    }
    xtpsubmitoptions options[2] = {option, option};
    xtpinfo info;
    XtpSample before;
    xtpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 15) {
            xtpsession* instance = NULL;
            if (xtpCreate(&config, &events, NULL, &instance) != XTP_OK ||
                xtpClose(instance, 1) != XTP_CLOSED || xtpDestroy(instance) != XTP_OK) return 0;
        } else if (scenario == 16) {
            if (xtpBind(s, &binding, 1, &id) != XTP_OK || xtpUnbind(s, id, 1) != XTP_OK) goto fail;
        } else if (scenario == 17) {
            if (xtpInfo(s, &info) != XTP_OK || !info.Bound || info.BindingID != 1 || info.Pending) goto fail;
        } else if (scenario == 18 || scenario == 29) {
            xtpreadprogress p;
            if (xtpInput(s, 1, 1, input, false, 1, &p) != XTP_OK || p.Used != 58 || p.Frames != 1) goto fail;
        } else if (scenario == 19 || scenario == 20) {
            xtpoperationtoken op;
            if (xtpSubmit(s, &message, &option, 1, &op) != XTP_OK) goto fail;
            if (scenario == 19) {
                xtpoutput out;
                if (xtpOutput(s, 1, &out) != XTP_OK || out.Data.Size != 34 || out.Frames != 1 ||
                    xtpAdvance(s, out.Ticket, out.Data.Size, 1) != XTP_OK) goto fail;
            } else {
                xtpwriteprogress p;
                if (xtpDrain(s, 1, writeOffer, NULL, NULL, 1, &p) != XTP_OK || p.Bytes != 34 || p.Frames != 1)
                    goto fail;
            }
        } else if (scenario == 21 || scenario == 35) {
            xtpoperationtoken ops[2];
            xtpwriteprogress p;
            if (xtpSubmitBatch(s, messages, 2, options, 1, ops) != XTP_OK ||
                xtpDrain(s, 1, writeOffer, NULL, NULL, 1, &p) != XTP_OK || p.Bytes != (scenario == 21 ? 68u : 89u) || p.Frames != 2)
                goto fail;
        } else if (scenario == 22) {
            xtpwsinput cursor = {s, 1, 1, false};
            xtpreadprogress p;
            if (xtpWsBegin(&cursor, XWS_OPCODE_BINARY) != XTP_OK || !cursor.Active ||
                xtpWsData(&cursor, input, 1, &p) != XTP_OK || p.Used != 58 || p.Frames != 1 ||
                xtpWsEnd(&cursor, 1, &p) != XTP_OK || cursor.Active) goto fail;
        } else if (scenario == 27 || scenario == 28) {
            xtpoperationtoken op;
            xtpwriteprogress p;
            size_t size = scenario == 27 ? 47 : 54;
            if (xtpSubmit(s, &message, &option, 1, &op) != XTP_OK ||
                xtpDrain(s, 1, writeOffer, NULL, NULL, 1, &p) != XTP_OK || p.Bytes != size || p.Frames != 1)
                goto fail;
        } else if (scenario == 30) {
            packet.MessageID = i + 1;
            size_t size;
            if (xtpEncode(&packet, 1, &config.Reader.Codec, request, sizeof(request), &size) != XTP_OK ||
                size != sizeof(request)) goto fail;
            input = (xbytesview){request, size};
            xtpreadprogress received;
            xtpwriteprogress sent;
            if (xtpInput(s, 1, 1, input, false, 1, &received) != XTP_OK || received.Used != 32 ||
                received.Frames != 1 || xtpDrain(s, 1, writeOffer, NULL, NULL, 1, &sent) != XTP_OK ||
                sent.Bytes != 54 || sent.Frames != 1) goto fail;
        } else goto fail;
    }
    double elapsed = xrtTimer() - start;
    xtpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    if (!s) return 1;
    if (xtpInfo(s, &info) != XTP_OK || ((scenario == 18 || scenario == 22 || scenario == 29 || scenario == 30) && info.Messages != count) ||
        ((scenario == 19 || scenario == 20 || scenario == 27 || scenario == 28) && info.Completed != count) ||
        ((scenario == 21 || scenario == 35) && info.Completed != count * 2)) goto fail;
    return xtpClose(s, 1) == XTP_CLOSED && xtpDestroy(s) == XTP_OK;
fail:
    if (s) {
        while (xtpClose(s, 1) == XTP_AGAIN) {}
        xtpDestroy(s);
    }
    return 0;
}

static int measureBatchCodec(size_t count, int scenario, XtpSample* sample)
{
    xtpcodecconfig config;
    xtpCodecConfigInit(&config);
    const xbytesview value = {(const uint8_t*)"\0ab", 3};
    const xtpfield field = {{"z", 1}, value};
    xtppacket item = {.Type = XTP_NOTIFY, .Command = xtpCmdID(7), .Body = {(const uint8_t*)"hi", 2}};
    xtppacket packets[] = {item, item};
    size_t expected = 68;
    if (scenario >= 33) {
        packets[0].Params = xtpArray(&value, 1);
        packets[1].Params = xtpTable(&field, 1);
        expected = 89;
    }
    uint8_t wire[89];
    XtpSample before;
    xtpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        size_t n;
        xtpresult code;
        if (scenario == 31 || scenario == 33)
            code = xtpEncodeSize(packets, 2, &config, &n);
        else
            code = xtpEncode(packets, 2, &config, wire, sizeof(wire), &n);
        if (code != XTP_OK || n != expected) return 0;
    }
    double elapsed = xrtTimer() - start;
    xtpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    if (scenario == 32 || scenario == 34) {
        size_t a, b;
        uint8_t reference[89];
        if (xtpEncode(packets, 1, &config, reference, sizeof(reference), &a) != XTP_OK ||
            xtpEncode(packets + 1, 1, &config, reference + a, sizeof(reference) - a, &b) != XTP_OK ||
            a + b != expected || memcmp(wire, reference, expected)) return 0;
    }
    return 1;
}

int xtpReference(size_t count, int scenario, XtpSample* sample)
{
    if (scenario >= 31 && scenario <= 34) return measureBatchCodec(count, scenario, sample);
    static const unsigned char input[] = {
        'x','t','p',3,58,0,0,0,0,0,0,0,0,0,0,0,5,0,4,0,20,0,0,0,0,0,0,0,0,0,0,0,
        'p','o','s','t',2,0,1,0,4,0,0,0,2,0,6,0,0,0,'z',0,'a','b','a','a','h','i'
    };
    if (scenario == 23 || scenario == 24) return measurePolicy(count, scenario, sample);
    if (scenario >= 15) return measureSession(count, scenario, (xbytesview){input, sizeof(input)}, sample);
    if (scenario >= 8) return measureReader(count, scenario, (xbytesview){input, sizeof(input)}, sample);
    unsigned char output[sizeof(input)];
    xtpcodecconfig config;
    xtpCodecConfigInit(&config);
    xtpfield fields[] = {
        {{"z", 1}, {(const unsigned char*)"\0ab", 3}}, {{"aa", 2}, {NULL, 0}},
    };
    xtppacket packet = {0};
    packet.Type = XTP_NOTIFY;
    packet.Command = xtpCmdName((xstrview){"post", 4});
    packet.Body = (xbytesview){(const unsigned char*)"hi", 2};
    if (scenario == 0) packet.Params = xtpTable(fields, 2);
    XtpSample before;
    xtpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        bool ok = false;
        size_t size = 0;
        if (scenario == 0)
            ok = xtpEncode(&packet, 1, &config, output, sizeof(output), &size) == XTP_OK && size == 58;
        else if (scenario == 1 || scenario == 2) {
            xtpframeview frame;
            if (xtpDecode((xbytesview){input, sizeof(input)}, &config, &frame) != XTP_OK) return 0;
            if (scenario == 1) ok = frame.Body.Size == 2 && frame.Params.Count == 2;
            else {
                xbytesview found;
                ok = xtpParamFind(&frame.Params, (xstrview){"z", 1}, &found) == XTP_PARAM_FOUND && found.Size == 3;
            }
        } else if (scenario == 3)
            ok = xtpEncodeSize(&packet, 1, &config, &size) == XTP_OK && size == 38;
        else if (scenario >= 4 && scenario <= 7) {
            xtpframeview frame;
            if (xtpDecode((xbytesview){input, sizeof(input)}, &config, &frame) != XTP_OK) return 0;
            if (scenario != 5) {
                xbytesview first, second;
                if (xtpParamAt(&frame.Params, 0, &first) != XTP_PARAM_FOUND || first.Size != 3) return 0;
                if (scenario == 7 && xtpDecode((xbytesview){input, sizeof(input)}, &config, &frame) != XTP_OK)
                    return 0;
                ok = xtpParamAt(&frame.Params, 1, &second) == XTP_PARAM_FOUND && second.Size == 0;
            } else {
                xtpparamiter iter = xtpParams(&frame.Params);
                xtpparamentry item;
                ok = xtpParamNext(&iter, &item) == XTP_PARAM_FOUND && item.Value.Size == 3 &&
                    xtpParamNext(&iter, &item) == XTP_PARAM_FOUND && item.Value.Size == 0 &&
                    xtpParamNext(&iter, &item) == XTP_PARAM_MISSING;
            }
        }
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    xtpSampleHeap(sample);
    if (scenario == 0 && memcmp(output, input, sizeof(input))) return 0;
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

/* Run on the connection's worker. Queue the same complete reliable record
 * repeatedly, excluding connection setup and the peer's subsequent reads. */
int xtpReferenceWs(xwsconn* connection, xbytesview data, size_t count, XtpSample* sample)
{
    xtpoutput output = {.Data = data, .Mode = XTP_INPUT_RECORD, .Reliable = true, .Frames = 1};
    XtpSample before;
    xtpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        size_t accepted = 0;
        if (xtpWsWrite(connection, &output, &accepted) != XTP_OK || accepted != 34) return 0;
    }
    double elapsed = xrtTimer() - start;
    xtpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}
