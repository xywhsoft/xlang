#ifndef XLANG_XTP_SESSION_H
#define XLANG_XTP_SESSION_H

#include "xlang_xtp_reader.h"
#include "xlang_xrudp_session.h"

typedef struct XL6XtpConfig {
    XL6XtpReaderConfig Reader;
    size_t MaxPending, MaxIncomingRequests, MaxLanes, MaxTxFrames, MaxTxBytes, BatchBytes;
    size_t ResponseReserveBytes, ResponseReserveFrames, MaxResponseBytes, MaxSessionBytes, DedupWindow;
    uint64_t DefaultOperationTimeoutUs, IncomingRequestTimeoutUs;
    xtpdeliveryconfig Delivery;
} XL6XtpConfig;

typedef struct XL6XtpEvents {
    xtpdecision (*OnMessage)(xtpsession*, const xtpmessageview*, void*);
    void (*OnComplete)(xtpsession*, const xtpcompletion*, void*);
    void (*OnFault)(xtpsession*, const xtpfault*, void*);
    void* Data;
} XL6XtpEvents;

typedef struct XL6XtpSession {
    xtpsession* Native;
    XL6XtpReaderOwner Owner;
    xtpreadprogress LastProgress;
    xtpwriteprogress LastWrite;
} XL6XtpSession;

typedef struct XL6XtpMessageInfo {
    unsigned int Type;
    uint64_t MessageID;
    unsigned int CommandKind, CommandID, ParamKind;
    size_t ParamCount;
    xtprequesttoken Request;
} XL6XtpMessageInfo;

typedef struct XL6XtpCompletionInfo {
    xtpoperationtoken Operation;
    unsigned int Type;
    uint64_t MessageID;
    unsigned int Reason, Knowledge;
    int LocalResult;
    bool HasRemoteStatus;
    int Status;
    unsigned int ParamKind;
    size_t ParamCount;
} XL6XtpCompletionInfo;

typedef struct XL6XtpMessage {
    unsigned int Type, CommandKind, CommandID;
} XL6XtpMessage;

typedef struct XL6XtpOptions {
    uint64_t DeadlineUs;
    unsigned int LaneID;
    bool Replay;
} XL6XtpOptions;

typedef struct XL6XtpOutputInfo {
    xtpoutputticket Ticket;
    uint64_t BindingID, DeadlineUs;
    unsigned int LaneID, Mode;
    bool Reliable;
    unsigned char Priority;
    size_t Frames;
} XL6XtpOutputInfo;

extern const XL6_ForeignViewDescriptorV1 xl6XtpSessionPolicy;
void xl6XtpConfigInit(XL6XtpConfig*);
int xl6XtpSessionCreate(const XL6XtpConfig*, const XL6XtpEvents*, const XL6XtpReaderOwner*, XL6XtpSession**);
void xl6XtpSessionRollback(XL6XtpSession*);

/* Emit the checked release only for programs that actually use an owned
 * session. A codec-only standalone need not link the foreign-view runtime. */
static inline bool xl6XtpSessionRelease(XL6_ForeignView* view)
{
    XL6_ForeignViewCallV1 call = {0};
    if (!xl6ForeignViewCallBeginV1(view, &call, NULL, 0)) return false;
    xtpinfo info;
    bool closed = xtpInfo(((const XL6XtpSession*)call.raw)->Native, &info) == XTP_OK && info.Closed;
    bool ended = xl6ForeignViewCallEndV1(&call);
    if (!ended) return false;
    if (!closed) {
        xrtSetErrorInfo(XERR_STATE, "xtp.session", XTP_E_STATE, "finish closing the XTP session before release");
        return false;
    }
    return xl6ForeignViewCloseV1(view);
}

static inline void xl6XtpFaultInfo(const xtpfault* fault, xtpfault* info) { *info = *fault; }

static inline void xl6XtpMessageInfo(const xtpmessageview* m, XL6XtpMessageInfo* info)
{
    *info = (XL6XtpMessageInfo){m->Type, m->MessageID, m->Command.Kind,
        m->Command.Kind == XTP_COMMAND_ID ? m->Command.As.ID : 0, m->Params.Kind, m->Params.Count, m->Request};
}

static inline void xl6XtpCompletionInfo(const xtpcompletion* c, XL6XtpCompletionInfo* info)
{
    *info = (XL6XtpCompletionInfo){c->Operation, c->Type, c->MessageID, c->Reason, c->Knowledge,
        c->LocalResult, c->HasRemoteStatus, c->Status, c->Params.Kind, c->Params.Count};
}

static inline void xl6XtpMessageName(const xtpmessageview* m, xbytesview* output)
{
    xstrview name = m->Command.Kind == XTP_COMMAND_NAME ? m->Command.As.Name : (xstrview){"", 0};
    *output = (xbytesview){(const uint8_t*)name.Data, name.Size};
}

static inline void xl6XtpMessageBody(const xtpmessageview* m, xbytesview* data) { *data = m->Body; }
static inline void xl6XtpMessagePacket(const xtpmessageview* m, xbytesview* data) { *data = m->Packet; }

static inline void xl6XtpCompletionBody(const xtpcompletion* c, xbytesview* data)
{
    *data = c->Body.Size ? c->Body : (xbytesview){(const uint8_t*)"", 0};
}

static inline void xl6XtpCompletionPacket(const xtpcompletion* c, xbytesview* data)
{
    *data = c->Packet.Size ? c->Packet : (xbytesview){(const uint8_t*)"", 0};
}

static inline int xl6XtpMessageSlice(const xtpmessageview* item, const XL6XtpSpan* part, xbytesview* output)
{
    return xl6XtpSlice(item->Packet, part, output);
}

static inline int xl6XtpMessageAt(const xtpmessageview* item, size_t index, XL6XtpSpan* output)
{
    return xl6XtpLookupAt(&item->Params, item->Packet.Data, index, output);
}

static inline int xl6XtpMessageFind(const xtpmessageview* item, xbytesview key, XL6XtpSpan* output)
{
    return xl6XtpLookupFind(&item->Params, item->Packet.Data, key, output);
}

static inline void xl6XtpMessageParams(const xtpmessageview* item, XL6XtpParamVisitor visit, void* user)
{
    xl6XtpVisitParams(&item->Params, item->Packet.Data, visit, user);
}

static inline int xl6XtpCompletionSlice(const xtpcompletion* item, const XL6XtpSpan* part, xbytesview* output)
{
    return xl6XtpSlice(item->Packet, part, output);
}

static inline int xl6XtpCompletionAt(const xtpcompletion* item, size_t index, XL6XtpSpan* output)
{
    return xl6XtpLookupAt(&item->Params, item->Packet.Data, index, output);
}

static inline int xl6XtpCompletionFind(const xtpcompletion* item, xbytesview key, XL6XtpSpan* output)
{
    return xl6XtpLookupFind(&item->Params, item->Packet.Data, key, output);
}

static inline void xl6XtpCompletionParams(const xtpcompletion* item, XL6XtpParamVisitor visit, void* user)
{
    xl6XtpVisitParams(&item->Params, item->Packet.Data, visit, user);
}

static inline int xl6XtpSessionBind(XL6XtpSession* s, bool authenticated, bool allowPlaintext, uint64_t nowUs,
    const xtplane* lanes, size_t count, uint64_t* id)
{
    xtpbinding binding = {lanes, count, authenticated, allowPlaintext, NULL};
    return xtpBind(s->Native, &binding, nowUs, id);
}

static inline int xl6XtpSessionUnbind(XL6XtpSession* s, uint64_t binding, uint64_t nowUs)
{
    return xtpUnbind(s->Native, binding, nowUs);
}

static inline int xl6XtpSessionInput(XL6XtpSession* s, uint64_t binding, unsigned int lane,
    const void* input, size_t size, bool recordEnd, uint64_t nowUs, xtpreadprogress* progress)
{
    *progress = (xtpreadprogress){0};
    int rc = xtpInput(s->Native, binding, lane, (xbytesview){input, size}, recordEnd, nowUs, progress);
    if (rc != XTP_E_ARGUMENT && rc != XTP_E_STATE) s->LastProgress = *progress;
    return rc;
}

static inline int xl6XtpSessionRange(XL6XtpSession* s, uint64_t binding, unsigned int lane,
    const void* data, size_t size, size_t offset, size_t count, bool recordEnd, uint64_t nowUs,
    xtpreadprogress* progress)
{
    if (offset > size || count > size - offset) return XTP_E_ARGUMENT;
    const uint8_t* first = count ? (const uint8_t*)data + offset : NULL;
    return xl6XtpSessionInput(s, binding, lane, first, count, recordEnd, nowUs, progress);
}

static inline void xl6XtpSessionProgress(const XL6XtpSession* s, xtpreadprogress* p) { *p = s->LastProgress; }

/* The initializer borrows static lists. Project them by value without
 * exporting addresses. Reject changes to the pinned list sizes. */
typedef struct XL6XtpTlsPolicy {
    size_t VersionCount, CipherCount, GroupCount, SignatureCount;
    int64_t Versions[1], Ciphers[2], Groups[1], Signatures[2], KeySharePolicy;
} XL6XtpTlsPolicy;

static inline int xl6XtpTlsPolicyInit(bool chachaOnly, XL6XtpTlsPolicy* output)
{
    xtlspolicy policy;
    xtpTlsPolicyInit(&policy, chachaOnly);
    if (policy.VersionCount != 1 || policy.CipherCount != (chachaOnly ? 1u : 2u)
        || policy.GroupCount != 1 || policy.SignatureCount != 2) {
        xrtSetErrorInfo(XERR_STATE, "xtp.policy", XTP_E_STATE, "unexpected XTP TLS policy size");
        return 0;
    }
    *output = (XL6XtpTlsPolicy){policy.VersionCount, policy.CipherCount, policy.GroupCount,
        policy.SignatureCount, {policy.Versions[0]}, {policy.Ciphers[0], chachaOnly ? 0 : policy.Ciphers[1]},
        {policy.Groups[0]}, {policy.Signatures[0], policy.Signatures[1]}, policy.KeySharePolicy};
    return 1;
}

/* An xtpwsinput retains a session pointer, so only the three value fields
 * cross the language boundary. Bind the native pointer to the checked receiver
 * for the duration of each call. Data never changes Active. */
typedef struct XL6XtpWsInput {
    uint64_t Binding;
    unsigned int Lane;
    bool Active;
} XL6XtpWsInput;

static inline int xl6XtpWsBegin(XL6XtpSession* s, XL6XtpWsInput input, unsigned char opcode,
    XL6XtpWsInput* next)
{
    xtpwsinput cursor = {s->Native, input.Binding, input.Lane, input.Active};
    int rc = xtpWsBegin(&cursor, (xwsopcode)opcode);
    *next = (XL6XtpWsInput){cursor.Binding, cursor.Lane, cursor.Active};
    return rc;
}

static inline int xl6XtpWsData(XL6XtpSession* s, XL6XtpWsInput input, const void* data,
    size_t size, uint64_t nowUs, xtpreadprogress* progress)
{
    xtpwsinput cursor = {s->Native, input.Binding, input.Lane, input.Active};
    *progress = (xtpreadprogress){0};
    int rc = xtpWsData(&cursor, (xbytesview){data, size}, nowUs, progress);
    if (rc != XTP_E_ARGUMENT && rc != XTP_E_STATE) s->LastProgress = *progress;
    return rc;
}

static inline int xl6XtpWsDataRange(XL6XtpSession* s, XL6XtpWsInput input, const void* data,
    size_t size, size_t offset, size_t count, uint64_t nowUs, xtpreadprogress* progress)
{
    if (offset > size || count > size - offset) return XTP_E_ARGUMENT;
    const uint8_t* first = count ? (const uint8_t*)data + offset : NULL;
    return xl6XtpWsData(s, input, first, count, nowUs, progress);
}

static inline int xl6XtpWsEnd(XL6XtpSession* s, XL6XtpWsInput input, uint64_t nowUs,
    XL6XtpWsInput* next, xtpreadprogress* progress)
{
    xtpwsinput cursor = {s->Native, input.Binding, input.Lane, input.Active};
    *progress = (xtpreadprogress){0};
    int rc = xtpWsEnd(&cursor, nowUs, progress);
    if (rc != XTP_E_ARGUMENT && rc != XTP_E_STATE) s->LastProgress = *progress;
    *next = (XL6XtpWsInput){cursor.Binding, cursor.Lane, cursor.Active};
    return rc;
}

static inline int xl6XtpSessionEnd(XL6XtpSession* s, uint64_t binding, unsigned int lane, uint64_t nowUs)
{
    return xtpEnd(s->Native, binding, lane, nowUs);
}

static inline int xl6XtpSessionResume(XL6XtpSession* s, uint64_t binding, unsigned int lane, uint64_t nowUs)
{
    return xtpResume(s->Native, binding, lane, nowUs);
}

static inline xtpmessage xl6XtpNativeMessage(const XL6XtpMessage* message, xbytesview name, xbytesview body)
{
    xtpcommand command = {(xtpcommandkind)message->CommandKind, {0}};
    if (command.Kind == XTP_COMMAND_ID) command = xtpCmdID(message->CommandID);
    if (command.Kind == XTP_COMMAND_NAME) command = xtpCmdName((xstrview){(const char*)name.Data, name.Size});
    return (xtpmessage){(xtpmessagekind)message->Type, command, xtpTable(NULL, 0), body};
}

typedef struct XL6XtpItem {
    XL6XtpMessage Message;
    xbytesview Name, Body;
    XL6XtpOptions Options;
} XL6XtpItem;

typedef struct XL6XtpItemParams {
    XL6XtpItem Item;
    XL6XtpParamRange Params;
} XL6XtpItemParams;

typedef struct XL6XtpOperations {
    size_t Count;
    xtpoperationtoken Entries[XTP_BATCH_MAX];
} XL6XtpOperations;

int xl6XtpSessionViewBatch(xtpsession*, uint64_t, const XL6XtpItem*, size_t, XL6XtpOperations*);

static inline int xl6XtpSessionBatch(XL6XtpSession* s, uint64_t nowUs, const XL6XtpItem* items,
    size_t count, XL6XtpOperations* operations)
{
    return xl6XtpSessionViewBatch(s->Native, nowUs, items, count, operations);
}

int xl6XtpSessionViewBatchParams(xtpsession* s, uint64_t nowUs, const XL6XtpItemParams* items, size_t count,
    const xbytesview* values, size_t valueCount, const xtpfield* fields, size_t fieldCount, XL6XtpOperations* operations);

static inline int xl6XtpSessionBatchParams(XL6XtpSession* s, uint64_t nowUs, const XL6XtpItemParams* items,
    size_t count, const xbytesview* values, size_t valueCount, const xtpfield* fields, size_t fieldCount,
    XL6XtpOperations* operations)
{
    return xl6XtpSessionViewBatchParams(s->Native, nowUs, items, count, values, valueCount, fields, fieldCount, operations);
}

static inline int xl6XtpSessionBindDelivery(XL6XtpSession* s, bool authenticated, const xtpdeliveryproof* proof,
    uint64_t nowUs, const xtplane* lanes, size_t count, uint64_t* id)
{
    xtpbinding binding = {lanes, count, authenticated, false, proof};
    return xtpBind(s->Native, &binding, nowUs, id);
}

static inline int xl6XtpSubmitParams(xtpsession* s, const XL6XtpMessage* message, xbytesview name,
    xbytesview body, const XL6XtpOptions* options, uint64_t nowUs, xtpparams params, xtpoperationtoken* token)
{
    xtpmessage m = xl6XtpNativeMessage(message, name, body);
    m.Params = params;
    xtpsubmitoptions opts = {options->DeadlineUs, options->LaneID, options->Replay, NULL};
    return xtpSubmit(s, &m, &opts, nowUs, token);
}

static inline int xl6XtpSessionViewSubmit(xtpsession* s, const XL6XtpMessage* message, xbytesview name,
    xbytesview body, const XL6XtpOptions* options, uint64_t nowUs, xtpoperationtoken* token)
{
    return xl6XtpSubmitParams(s, message, name, body, options, nowUs, xtpTable(NULL, 0), token);
}

static inline int xl6XtpSessionViewSubmitArray(xtpsession* s, const XL6XtpMessage* message, xbytesview name,
    xbytesview body, const XL6XtpOptions* options, uint64_t nowUs, const xbytesview* items, size_t count,
    xtpoperationtoken* token)
{
    return xl6XtpSubmitParams(s, message, name, body, options, nowUs, xtpArray(items, count), token);
}

static inline int xl6XtpSessionViewSubmitTable(xtpsession* s, const XL6XtpMessage* message, xbytesview name,
    xbytesview body, const XL6XtpOptions* options, uint64_t nowUs, const xtpfield* items, size_t count,
    xtpoperationtoken* token)
{
    return xl6XtpSubmitParams(s, message, name, body, options, nowUs, xtpTable(items, count), token);
}

static inline int xl6XtpSessionSubmit(XL6XtpSession* s, const XL6XtpMessage* message, xbytesview name,
    xbytesview body, const XL6XtpOptions* options, uint64_t nowUs, xtpoperationtoken* token)
{
    return xl6XtpSubmitParams(s->Native, message, name, body, options, nowUs, xtpTable(NULL, 0), token);
}

static inline int xl6XtpSessionSubmitArray(XL6XtpSession* s, const XL6XtpMessage* message, xbytesview name,
    xbytesview body, const XL6XtpOptions* options, uint64_t nowUs, const xbytesview* items, size_t count,
    xtpoperationtoken* token)
{
    return xl6XtpSubmitParams(s->Native, message, name, body, options, nowUs, xtpArray(items, count), token);
}

static inline int xl6XtpSessionSubmitTable(XL6XtpSession* s, const XL6XtpMessage* message, xbytesview name,
    xbytesview body, const XL6XtpOptions* options, uint64_t nowUs, const xtpfield* items, size_t count,
    xtpoperationtoken* token)
{
    return xl6XtpSubmitParams(s->Native, message, name, body, options, nowUs, xtpTable(items, count), token);
}

static inline int xl6XtpSessionViewReply(xtpsession* s, xtprequesttoken request, int status,
    xbytesview body, uint64_t nowUs)
{
    xtpresponse response = {status, xtpTable(NULL, 0), body};
    return xtpReply(s, request, &response, nowUs);
}

static inline int xl6XtpSessionViewReplyArray(xtpsession* s, xtprequesttoken request, int status,
    xbytesview body, uint64_t nowUs, const xbytesview* items, size_t count)
{
    xtpresponse response = {status, xtpArray(items, count), body};
    return xtpReply(s, request, &response, nowUs);
}

static inline int xl6XtpSessionViewReplyTable(xtpsession* s, xtprequesttoken request, int status,
    xbytesview body, uint64_t nowUs, const xtpfield* items, size_t count)
{
    xtpresponse response = {status, xtpTable(items, count), body};
    return xtpReply(s, request, &response, nowUs);
}

static inline int xl6XtpSessionReply(XL6XtpSession* s, xtprequesttoken request, int status,
    xbytesview body, uint64_t nowUs)
{
    xtpresponse response = {status, xtpTable(NULL, 0), body};
    return xtpReply(s->Native, request, &response, nowUs);
}

static inline int xl6XtpSessionReplyArray(XL6XtpSession* s, xtprequesttoken request, int status,
    xbytesview body, uint64_t nowUs, const xbytesview* items, size_t count)
{
    xtpresponse response = {status, xtpArray(items, count), body};
    return xtpReply(s->Native, request, &response, nowUs);
}

static inline int xl6XtpSessionReplyTable(XL6XtpSession* s, xtprequesttoken request, int status,
    xbytesview body, uint64_t nowUs, const xtpfield* items, size_t count)
{
    xtpresponse response = {status, xtpTable(items, count), body};
    return xtpReply(s->Native, request, &response, nowUs);
}

static inline void xl6XtpOutputInfo(const xtpoutput* o, XL6XtpOutputInfo* info)
{
    *info = (XL6XtpOutputInfo){o->Ticket, o->BindingID, o->DeadlineUs, o->LaneID, o->Mode, o->Reliable,
        o->Priority, o->Frames};
}

static inline size_t xl6XtpOutputSize(const xtpoutput* o) { return o->Data.Size; }
static inline void xl6XtpOutputData(const xtpoutput* o, xbytesview* data) { *data = o->Data; }
static inline void xl6XtpAccepted(size_t* accepted, size_t count) { *accepted = count; }

static inline int xl6XtpSessionDrain(XL6XtpSession* s, unsigned int lane, xtpwriteproc write, void* data,
    const xtpwritebudget* budget, uint64_t nowUs, xtpwriteprogress* progress)
{
    *progress = (xtpwriteprogress){0};
    int rc = xtpDrain(s->Native, lane, write, data, budget, nowUs, progress);
    s->LastWrite = *progress;
    return rc;
}

int xl6XtpDrainTcp(XL6XtpSession* session, unsigned int lane, xvalue* transport,
    const xtpwritebudget* budget, uint64_t nowUs, xtpwriteprogress* progress);
int xl6XtpWriteTcp(const xtpoutput* output, xvalue* transport, size_t* accepted);
int xl6XtpDrainTls(XL6XtpSession* session, unsigned int lane, xvalue* transport,
    const xtpwritebudget* budget, uint64_t nowUs, xtpwriteprogress* progress);
int xl6XtpWriteTls(const xtpoutput* output, xvalue* transport, size_t* accepted);

/* Keep the typed XRUDP owner under its normal call guard for the complete
 * synchronous turn. Neither writer escapes or acquires a transport reference. */
static inline int xl6XtpDrainRudp(XL6XtpSession* s, unsigned int lane, XL6RudpSession* transport,
    unsigned int streamID, unsigned int channelID, const xtpwritebudget* budget, uint64_t nowUs,
    xtpwriteprogress* progress)
{
    xtpxrudpwriter writer = {transport->Native, streamID, channelID, nowUs};
    return xl6XtpSessionDrain(s, lane, xtpXrudpWrite, &writer, budget, nowUs, progress);
}

static inline int xl6XtpWriteRudp(const xtpoutput* output, XL6RudpSession* transport,
    unsigned int streamID, unsigned int channelID, uint64_t nowUs, size_t* accepted)
{
    xtpxrudpwriter writer = {transport->Native, streamID, channelID, nowUs};
    return xtpXrudpWrite(&writer, output, accepted);
}

/* The connection is borrowed on its worker. Never pass the owning session
 * across threads. The worker gets immutable bytes and a copy of the offer
 * metadata. Only the session owner can advance the original ticket. */
static inline int xl6XtpWsWrite(xwsconn* connection, const XL6XtpOutputInfo* info, const void* bytes,
    size_t size, size_t* accepted)
{
    xtpoutput output = {{bytes, size}, info->Ticket, info->BindingID, info->DeadlineUs, info->LaneID,
        (xtpinputmode)info->Mode, info->Reliable, info->Priority, info->Frames};
    *accepted = 0;
    return xtpWsWrite(connection, &output, accepted);
}

static inline void xl6XtpSessionWritten(const XL6XtpSession* s, xtpwriteprogress* p) { *p = s->LastWrite; }

/* Keep the native status independent from checked view conversion.
 * Copy the borrowed offer before the caller may enter this session again. */
static inline int xl6XtpSessionOutput(XL6XtpSession* s, unsigned int lane, int* status,
    XL6XtpOutputInfo* info, xbytesview* data)
{
    xtpoutput o;
    *status = xtpOutput(s->Native, lane, &o);
    if (*status == XTP_OK) {
        xl6XtpOutputInfo(&o, info);
        *data = o.Data;
    } else {
        *info = (XL6XtpOutputInfo){0};
        *data = (xbytesview){0};
    }
    return 1;
}

static inline int xl6XtpSessionAdvance(XL6XtpSession* s, xtpoutputticket ticket, size_t count, uint64_t nowUs)
{
    return xtpAdvance(s->Native, ticket, count, nowUs);
}

static inline int xl6XtpSessionDrive(XL6XtpSession* s, uint64_t nowUs, uint64_t* due)
{
    return xtpDrive(s->Native, nowUs, due);
}

static inline int xl6XtpSessionClose(XL6XtpSession* s, uint64_t nowUs) { return xtpClose(s->Native, nowUs); }
static inline int xl6XtpSessionViewClose(xtpsession* s, uint64_t nowUs) { return xtpClose(s, nowUs); }
static inline int xl6XtpSessionInfo(const XL6XtpSession* s, xtpinfo* info) { return xtpInfo(s->Native, info); }
static inline int xl6XtpSessionViewInfo(const xtpsession* s, xtpinfo* info) { return xtpInfo(s, info); }

#endif
