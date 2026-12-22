#ifndef XLANG_XIMAP_SESSION_H
#define XLANG_XIMAP_SESSION_H

#include "xlang_ximap.h"
#include "xlang_xmail_net.h"
#include "xlang_xmail_tree.h"
#include "xlang_xmail_stream.h"
#include <__xl_runtime/xl6_foreign_view.h>
#include <__xl_runtime/xl6_native_handle.h>

typedef struct XL6ImapSession {
    ximapclient* Client;
    xvalue* Engine;
} XL6ImapSession;

typedef struct XL6ImapConfig {
    XL6MailNetConfig Net;
    uint16 Port;
    size_t CommandLineLimit;
} XL6ImapConfig;

typedef struct XL6ImapAuth {
    ximapauthmethod Method;
    bool InitialResponse, AllowPlaintext;
} XL6ImapAuth;

typedef struct XL6ImapAppend {
    size_t Size;
    ximapliteralmode Literal;
} XL6ImapAppend;

/* All byte ranges refer to the second return value, copied by the runtime. */
typedef struct XL6ImapEvent {
    XL6ImapResponse Response;
    XL6ImapLiteral Literal;
    int Kind, NextStatus;
    bool HasLiteral;
} XL6ImapEvent;

/* Value results contain no borrowed pointers or ranges into discarded bytes. */
typedef struct XL6ImapResponseSummary {
    int Kind, Status;
    size_t SourceSize;
} XL6ImapResponseSummary;

typedef struct XL6ImapEventSummary {
    int Kind, NextStatus, ResponseKind, Status;
    size_t SourceSize, LiteralSize;
    bool HasLiteral;
} XL6ImapEventSummary;

extern const XL6_ForeignViewDescriptorV1 xl6ImapClientPolicy;
int xl6ImapConfigInit(XL6ImapConfig*);
bool xl6ImapConfigValid(xvalue*, xvalue*, xstrview, const XL6ImapConfig*, xvalue*);
int xl6ImapAuthConfigInit(XL6ImapAuth*);
bool xl6ImapAuthConfigValid(const XL6ImapAuth*, xstrview, xstrview, xstrview);
int xl6ImapOpen(xvalue*, xvalue*, xstrview, const XL6ImapConfig*, int64, xvalue*, xvalue*, XL6ImapSession**);
void xl6ImapDestroy(XL6ImapSession*);
bool xl6ImapAuth(XL6ImapSession*, const XL6ImapAuth*, xstrview, xstrview, xstrview, int64, xvalue*);

bool xl6ImapCompressConfigValid(const ximapcompressconfig*);

/* Keep the typed token alive for the entire blocking call. */
static inline bool xl6ImapBorrowCancel(xvalue* cancel, XL6_NativeHandleAccessV1* access)
{
    if (!cancel || xrtValueType(cancel) == XVALUE_NULL) return true;
    return xl6NativeHandleAccessBeginV1(xrtValueObjectGet(cancel, XRT_STR_LITERAL("handle")),
        xl6CancellationTokenHandlePolicyV1Get(), XL6_NATIVE_HANDLE_ACCESS_CALL_V1, access);
}

static inline bool xl6ImapFinish(XL6_NativeHandleAccessV1* access, bool ok)
{
    if (!access->self) return ok;
    xerror* error = ok ? NULL : xrtTakeError();
    bool ended = xl6NativeHandleAccessEndV1(access);
    if (error) xrtSetErrorTake(error);
    return ok && ended;
}

static inline bool xl6ImapClose(XL6ImapSession* session, int64 timeout)
{
    return xrtImapClientClose(session->Client, timeout);
}

/* Omitted strings must not allocate a boxed empty string for each command. */
static inline bool xl6ImapShortAuthConfigValid(const XL6ImapAuth* options, xstrview user, xstrview secret)
{
    return xl6ImapAuthConfigValid(options, user, secret, (xstrview)XRT_STR_LITERAL(""));
}

static inline bool xl6ImapShortAuth(XL6ImapSession* session, const XL6ImapAuth* options,
    xstrview user, xstrview secret, int64 timeout)
{
    return xl6ImapAuth(session, options, user, secret, (xstrview)XRT_STR_LITERAL(""), timeout, NULL);
}

#define xl6ImapConfigValidDefault xl6ImapConfigValid
#define xl6ImapOpenDefault xl6ImapOpen
#define xl6ImapOpenCancel xl6ImapOpen
#define xl6ImapOpenTls xl6ImapOpen
#define xl6ImapAuthDefault xl6ImapAuth

static inline bool xl6ImapAbort(XL6ImapSession* session)
{
    return xrtImapClientAbort(session->Client);
}

static inline xbytesview xl6ImapTag(XL6ImapSession* session)
{
    xstrview tag = xrtImapClientTag(session->Client);
    return (xbytesview){(const uint8*)(tag.Data ? tag.Data : ""), tag.Size};
}

static inline XL6ImapResponse xl6ImapResponseRanges(ximapresponseview response)
{
    const char* data = response.Source.Data;
    return (XL6ImapResponse){xl6ImapRange(data, response.Source), xl6ImapRange(data, response.Tag),
        xl6ImapRange(data, response.Text), response.Kind, response.Status};
}

static inline int xl6ImapLastResponse(XL6ImapSession* session, XL6ImapResponse* output, xbytesview* source)
{
    ximapresponseview response;
    if (!xrtImapClientLastResponse(session->Client, &response)) return -1;
    *output = xl6ImapResponseRanges(response);
    *source = (xbytesview){(const uint8*)response.Source.Data, response.Source.Size};
    return 0;
}

static inline void xl6ImapEventRanges(const ximapevent* event, int status, XL6ImapEvent* output, xbytesview* source)
{
    *source = (xbytesview){(const uint8*)(event->Source.Data ? event->Source.Data : ""), event->Source.Size};
    *output = (XL6ImapEvent){.Kind = event->Kind, .NextStatus = status, .HasLiteral = event->HasLiteral};
    if (event->Kind == XIMAP_EVENT_RESPONSE) output->Response = xl6ImapResponseRanges(event->Response);
    if (event->HasLiteral) {
        const ximapliteralview* v = &event->Literal;
        output->Literal = (XL6ImapLiteral){xl6ImapRange(event->Source.Data, v->Source), v->Size,
            v->NonSynchronizing, v->Binary};
    }
}

static inline int xl6ImapMailboxInfoUpdate(const char* line, size_t size, const ximapmailboxinfo* current,
    int* status, ximapmailboxinfo* output)
{
    ximapresponseview response;
    if (!xrtImapResponseParse((xstrview){line, size}, &response)) return -1;
    *output = *current;
    *status = xrtImapMailboxInfoUpdate(&response, output);
    return *status == XMAIL_NEXT_ERROR ? -1 : 0;
}

static inline int xl6ImapMailboxInfoInit(ximapmailboxinfo* output)
{
    xrtImapMailboxInfoInit(output);
    return 1;
}

static inline int xl6ImapAppendConfigInit(XL6ImapAppend* output)
{
    ximapappendconfig cfg;
    xrtImapAppendConfigInit(&cfg);
    *output = (XL6ImapAppend){cfg.Size, cfg.Literal};
    return 1;
}

static inline int xl6ImapAppendResultInit(ximapappendresult* output)
{
    xrtImapAppendResultInit(output);
    return 1;
}

static inline int xl6ImapCompressConfigInit(ximapcompressconfig* output)
{
    xrtImapCompressConfigInit(output);
    return 1;
}

static inline unsigned int xl6ImapState(XL6ImapSession* session)
{
    return xrtImapClientState(session->Client);
}

static inline uint64 xl6ImapCapabilities(XL6ImapSession* session)
{
    return xrtImapClientCapabilities(session->Client);
}

static inline unsigned int xl6ImapSecurity(XL6ImapSession* session)
{
    return xrtImapClientSecurity(session->Client);
}

static inline size_t xl6ImapLiteralRemaining(XL6ImapSession* session)
{
    return xrtImapClientLiteralRemaining(session->Client);
}

static inline size_t xl6ImapCommandLimit(XL6ImapSession* session)
{
    return xrtImapClientCommandLimit(session->Client);
}

static inline uint64 xl6ImapAppendLimit(XL6ImapSession* session)
{
    return xrtImapClientAppendLimit(session->Client);
}

static inline size_t xl6ImapAppendRemaining(XL6ImapSession* session)
{
    return xrtImapClientAppendRemaining(session->Client);
}

static inline bool xl6ImapCompressed(XL6ImapSession* session)
{
    return xrtImapClientCompressed(session->Client);
}

static inline bool xl6ImapSend(XL6ImapSession* session, xstrview tag, xstrview command, xstrview arguments,
    int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientSend(session->Client, tag, command, arguments, timeout, access.raw));
}

#define xl6ImapSendDefault xl6ImapSend

static inline bool xl6ImapSendParts(XL6ImapSession* session, xstrview tag, xstrview command,
    const xstrview* parts, size_t count, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientSendParts(session->Client, tag, command, parts, count, timeout, access.raw));
}

#define xl6ImapSendPartsDefault xl6ImapSendParts

static inline bool xl6ImapWrite(XL6ImapSession* session, const void* payload, size_t size, int64 timeout,
    xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientWrite(session->Client, payload, size, timeout, access.raw));
}

#define xl6ImapWriteDefault xl6ImapWrite

static inline bool xl6ImapContinue(XL6ImapSession* session, xstrview line, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientContinue(session->Client, line, timeout, access.raw));
}

#define xl6ImapContinueDefault xl6ImapContinue

static inline int xl6ImapReceive(XL6ImapSession* session, int64 timeout, xvalue* cancel, XL6ImapEvent* output,
    xbytesview* source)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6ImapBorrowCancel(cancel, &access)) return -1;
    ximapevent event;
    int status = XMAIL_NEXT_ITEM;
    bool ok = xrtImapClientReceive(session->Client, &event, timeout, access.raw);
    if (!xl6ImapFinish(&access, ok)) return -1;
    xl6ImapEventRanges(&event, status, output, source);
    return 0;
}

#define xl6ImapReceiveDefault xl6ImapReceive

static inline int xl6ImapNext(XL6ImapSession* session, int64 timeout, xvalue* cancel, XL6ImapEvent* output,
    xbytesview* source)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6ImapBorrowCancel(cancel, &access)) return -1;
    ximapevent event;
    int status = xrtImapClientNext(session->Client, &event, timeout, access.raw);
    bool ok = status != XMAIL_NEXT_ERROR;
    if (!xl6ImapFinish(&access, ok)) return -1;
    xl6ImapEventRanges(&event, status, output, source);
    return 0;
}

#define xl6ImapNextDefault xl6ImapNext

static inline int xl6ImapLastSummary(XL6ImapSession* session, XL6ImapResponseSummary* output)
{
    ximapresponseview response;
    if (!xrtImapClientLastResponse(session->Client, &response)) return 0;
    *output = (XL6ImapResponseSummary){response.Kind, response.Status, response.Source.Size};
    return 1;
}

static inline void xl6ImapSummarize(const ximapevent* event, int status, XL6ImapEventSummary* output)
{
    *output = (XL6ImapEventSummary){.Kind = event->Kind, .NextStatus = status,
        .SourceSize = event->Source.Size, .HasLiteral = event->HasLiteral};
    if (event->Kind == XIMAP_EVENT_RESPONSE) {
        output->ResponseKind = event->Response.Kind;
        output->Status = event->Response.Status;
    }
    if (event->HasLiteral) output->LiteralSize = event->Literal.Size;
}

static inline int xl6ImapReceiveSummary(XL6ImapSession* session, int64 timeout, xvalue* cancel,
    XL6ImapEventSummary* output)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6ImapBorrowCancel(cancel, &access)) return 0;
    ximapevent event;
    bool ok = xrtImapClientReceive(session->Client, &event, timeout, access.raw);
    if (!xl6ImapFinish(&access, ok)) return 0;
    xl6ImapSummarize(&event, XMAIL_NEXT_ITEM, output);
    return 1;
}

#define xl6ImapReceiveSummaryDefault xl6ImapReceiveSummary

static inline int xl6ImapNextSummary(XL6ImapSession* session, int64 timeout, xvalue* cancel,
    XL6ImapEventSummary* output)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6ImapBorrowCancel(cancel, &access)) return 0;
    ximapevent event;
    int status = xrtImapClientNext(session->Client, &event, timeout, access.raw);
    if (!xl6ImapFinish(&access, status != XMAIL_NEXT_ERROR)) return 0;
    xl6ImapSummarize(&event, status, output);
    return 1;
}

#define xl6ImapNextSummaryDefault xl6ImapNextSummary

static inline int xl6ImapReadLiteral(XL6ImapSession* session, void* target, size_t size, int64 timeout,
    xvalue* cancel, size_t* output)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientReadLiteral(session->Client, target, size, output, timeout, access.raw));
}

#define xl6ImapReadLiteralDefault xl6ImapReadLiteral

static inline bool xl6ImapBegin(XL6ImapSession* session, xstrview command, xstrview arguments, int64 timeout,
    xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientBegin(session->Client, command, arguments, timeout, access.raw));
}

#define xl6ImapBeginDefault xl6ImapBegin

static inline bool xl6ImapBeginParts(XL6ImapSession* session, xstrview command, const xstrview* parts,
    size_t count, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientBeginParts(session->Client, command, parts, count, timeout, access.raw));
}

#define xl6ImapBeginPartsDefault xl6ImapBeginParts

static inline bool xl6ImapRefresh(XL6ImapSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientRefresh(session->Client, timeout, access.raw));
}

#define xl6ImapRefreshDefault xl6ImapRefresh

static inline bool xl6ImapNoop(XL6ImapSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientNoop(session->Client, timeout, access.raw));
}

#define xl6ImapNoopDefault xl6ImapNoop

static inline int xl6ImapSelect(XL6ImapSession* session, xstrview mailbox, int64 timeout, xvalue* cancel,
    ximapmailboxinfo* output)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientSelect(session->Client, mailbox, output, timeout, access.raw));
}

#define xl6ImapSelectDefault xl6ImapSelect

static inline int xl6ImapExamine(XL6ImapSession* session, xstrview mailbox, int64 timeout, xvalue* cancel,
    ximapmailboxinfo* output)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientExamine(session->Client, mailbox, output, timeout, access.raw));
}

#define xl6ImapExamineDefault xl6ImapExamine

static inline bool xl6ImapCheck(XL6ImapSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientCheck(session->Client, timeout, access.raw));
}

#define xl6ImapCheckDefault xl6ImapCheck

static inline bool xl6ImapUnselect(XL6ImapSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientUnselect(session->Client, timeout, access.raw));
}

#define xl6ImapUnselectDefault xl6ImapUnselect

static inline bool xl6ImapCloseMailbox(XL6ImapSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientCloseMailbox(session->Client, timeout, access.raw));
}

#define xl6ImapCloseMailboxDefault xl6ImapCloseMailbox

static inline bool xl6ImapCreateMailbox(XL6ImapSession* session, xstrview mailbox, int64 timeout,
    xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientCreateMailbox(session->Client, mailbox, timeout, access.raw));
}

#define xl6ImapCreateMailboxDefault xl6ImapCreateMailbox

static inline bool xl6ImapDeleteMailbox(XL6ImapSession* session, xstrview mailbox, int64 timeout,
    xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientDeleteMailbox(session->Client, mailbox, timeout, access.raw));
}

#define xl6ImapDeleteMailboxDefault xl6ImapDeleteMailbox

static inline bool xl6ImapRenameMailbox(XL6ImapSession* session, xstrview source, xstrview target,
    int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientRenameMailbox(session->Client, source, target, timeout, access.raw));
}

#define xl6ImapRenameMailboxDefault xl6ImapRenameMailbox

static inline bool xl6ImapSubscribe(XL6ImapSession* session, xstrview mailbox, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientSubscribe(session->Client, mailbox, timeout, access.raw));
}

#define xl6ImapSubscribeDefault xl6ImapSubscribe

static inline bool xl6ImapUnsubscribe(XL6ImapSession* session, xstrview mailbox, int64 timeout,
    xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientUnsubscribe(session->Client, mailbox, timeout, access.raw));
}

#define xl6ImapUnsubscribeDefault xl6ImapUnsubscribe

static inline bool xl6ImapBeginList(XL6ImapSession* session, xstrview reference, xstrview pattern,
    int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientBeginList(session->Client, reference, pattern, timeout, access.raw));
}

#define xl6ImapBeginListDefault xl6ImapBeginList

static inline bool xl6ImapBeginStatus(XL6ImapSession* session, xstrview mailbox, xstrview items,
    int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientBeginStatus(session->Client, mailbox, items, timeout, access.raw));
}

#define xl6ImapBeginStatusDefault xl6ImapBeginStatus

static inline bool xl6ImapBeginSearch(XL6ImapSession* session, xstrview criteria, bool uid, int64 timeout,
    xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientBeginSearch(session->Client, criteria, uid, timeout, access.raw));
}

#define xl6ImapBeginSearchDefault xl6ImapBeginSearch

static inline bool xl6ImapBeginFetch(XL6ImapSession* session, xstrview messages, xstrview items, bool uid,
    int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientBeginFetch(session->Client, messages, items, uid, timeout, access.raw));
}

#define xl6ImapBeginFetchDefault xl6ImapBeginFetch

static inline bool xl6ImapBeginStore(XL6ImapSession* session, xstrview messages, uint32 mode, xstrview flags,
    bool uid, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientBeginStore(session->Client, messages, mode, flags, uid, timeout, access.raw));
}

#define xl6ImapBeginStoreDefault xl6ImapBeginStore

static inline bool xl6ImapBeginCopy(XL6ImapSession* session, xstrview messages, xstrview mailbox, bool uid,
    int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientBeginCopy(session->Client, messages, mailbox, uid, timeout, access.raw));
}

#define xl6ImapBeginCopyDefault xl6ImapBeginCopy

static inline bool xl6ImapBeginMove(XL6ImapSession* session, xstrview messages, xstrview mailbox, bool uid,
    int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientBeginMove(session->Client, messages, mailbox, uid, timeout, access.raw));
}

#define xl6ImapBeginMoveDefault xl6ImapBeginMove

static inline bool xl6ImapBeginExpunge(XL6ImapSession* session, xstrview uidSet, int64 timeout,
    xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientBeginExpunge(session->Client, uidSet, timeout, access.raw));
}

#define xl6ImapBeginExpungeDefault xl6ImapBeginExpunge

static inline bool xl6ImapBeginIdle(XL6ImapSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientBeginIdle(session->Client, timeout, access.raw));
}

#define xl6ImapBeginIdleDefault xl6ImapBeginIdle

static inline bool xl6ImapEndIdle(XL6ImapSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientEndIdle(session->Client, timeout, access.raw));
}

#define xl6ImapEndIdleDefault xl6ImapEndIdle

static inline int xl6ImapBodyWrite(XL6ImapSession* session, uint32 message, xstrview section, bool uid,
    bool peek, XL6MailWrite write, void* data, size_t maxBytes, int64 timeout, xvalue* cancel, size_t* output)
{
    XL6MailSink sink = {write, data};
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientBodyWrite(session->Client, message, section, uid, peek, maxBytes,
            xl6MailDeliverChunk, &sink, output, timeout, access.raw));
}

#define xl6ImapBodyWriteDefault xl6ImapBodyWrite

static inline int xl6ImapBodyBytes(XL6ImapSession* session, uint32 message, xstrview section, bool uid,
    bool peek, size_t maxBytes, int64 timeout, xvalue* cancel, unsigned char** result, size_t* length)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6ImapBorrowCancel(cancel, &access)) return -1;
    *result = NULL;
    *length = 0;
    bytes data = xrtImapClientBodyBytes(session->Client, message, section, uid, peek,
        maxBytes, length, timeout, access.raw);
    if (!xl6ImapFinish(&access, data != NULL)) {
        xrtFree(data);
        return -1;
    }
    *result = data;
    return 0;
}

#define xl6ImapBodyBytesDefault xl6ImapBodyBytes

static inline void xl6ImapDropTree(xmailtree* tree)
{
    xl6MailTreeFree(tree);
}

static inline int xl6ImapMessageTree(XL6ImapSession* session, uint32 message, bool uid, bool peek,
    const xmailtreelimits* limits, int64 timeout, xvalue* cancel, xmailtree** output)
{
    *output = NULL;
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6ImapBorrowCancel(cancel, &access)) return -1;
    xmailtree* tree = xrtCalloc(1, sizeof(*tree));
    bool ok = tree && xrtImapClientMessageTree(session->Client, message, uid, peek,
        limits, tree, timeout, access.raw);
    if (!xl6ImapFinish(&access, ok)) {
        xerror* error = xrtTakeError();
        if (ok) xl6MailTreeFree(tree);
        else xrtFree(tree);
        if (error) xrtSetErrorTake(error);
        return -1;
    }
    *output = tree;
    return 0;
}

#define xl6ImapMessageTreeDefault xl6ImapMessageTree

static inline bool xl6ImapAppendBegin(XL6ImapSession* session, const XL6ImapAppend* options, xstrview mailbox,
    xstrview flags, xstrview internalDate, int64 timeout, xvalue* cancel)
{
    ximapappendconfig cfg = {mailbox, flags, internalDate, options->Size, options->Literal};
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientAppendBegin(session->Client, &cfg, timeout, access.raw));
}

#define xl6ImapAppendBeginDefault xl6ImapAppendBegin

static inline bool xl6ImapAppendWrite(XL6ImapSession* session, const void* payload, size_t size,
    int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientAppendWrite(session->Client, payload, size, timeout, access.raw));
}

#define xl6ImapAppendWriteDefault xl6ImapAppendWrite

static inline int xl6ImapAppendEnd(XL6ImapSession* session, int64 timeout, xvalue* cancel,
    ximapappendresult* output)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientAppendEnd(session->Client, output, timeout, access.raw));
}

#define xl6ImapAppendEndDefault xl6ImapAppendEnd

static inline int xl6ImapAppend(XL6ImapSession* session, const XL6ImapAppend* options, xstrview mailbox,
    xstrview flags, xstrview internalDate, const void* payload, size_t size, int64 timeout, xvalue* cancel,
    ximapappendresult* output)
{
    if (options->Size && size != options->Size) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    ximapappendconfig cfg = {mailbox, flags, internalDate, size, options->Literal};
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientAppend(session->Client, &cfg, payload, output, timeout, access.raw));
}

#define xl6ImapAppendDefault xl6ImapAppend

static inline bool xl6ImapCompress(XL6ImapSession* session, const ximapcompressconfig* options, int64 timeout,
    xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientCompress(session->Client, options, timeout, access.raw));
}

#define xl6ImapCompressDefault xl6ImapCompress

static inline bool xl6ImapLogout(XL6ImapSession* session, int64 timeout, xvalue* cancel)
{
    XL6_NativeHandleAccessV1 access = {0};
    return xl6ImapBorrowCancel(cancel, &access) &&
        xl6ImapFinish(&access, xrtImapClientLogout(session->Client, timeout, access.raw));
}

#define xl6ImapLogoutDefault xl6ImapLogout

#endif
